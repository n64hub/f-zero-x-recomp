// The 64DD Expansion Kit as a game of its own: its start, what its code needs told as it loads itself off the disk, the
// drive's font, and the disk the player gives it.
//
// On a console the cartridge is on the 64DD, sees the disk, and starts it: ovl_i11 (lib/fzerox
// src/overlays/ovl_i11/524920.c) leaves the disk two words about the cartridge, reads the disk's main block to the top
// of the Expansion Pak's 8 MB and has libleo's LeoBootGame jump to it. From there the cartridge's code never runs
// again. start() does what ovl_i11 and LeoBootGame do, from the state the runtime leaves a cartridge's start in (the
// cartridge's code loaded and registered, osMemSize 8 MB), so the USA game's own code, which finds no 64DD
// (patches/leo.c), needs no change. The Kit reads the cartridge's data and saves to its SRAM, so its entry is the USA
// game's with the same ROM; under an id of its own, its SRAM save isn't the USA game's.
//
// The functions ek.toml hooks (expansion_kit_*, at the end):
// - The loaders of the Kit's overlays (src/sys/disk/disk_drive_dd.c) read them off the disk by LBA, and the runtime has
//   to be told which code is where, as patches/overlays.c does for the cartridge's: overlays[] has each one's LBA.
// - osDriveRomInit sets the PI's registers for the drive's ROM; the runtime's own is called instead.
// - The Kit's reads through the drive's ROM handle are all of its font (LeoGetKAdr's address of a character's glyph,
//   src/overlays/expansion_kit/A2E90.c and src/sys/disk/leo_fault_dd.c), and the runtime has no such ROM. Each is
//   answered with the character drawn by drive_font.cpp.
// - Three waits of the Kit's only read memory until another of its threads changes it. On a console that thread takes the
//   CPU from the one that waits; the runtime changes threads only in a call to it, so each wait makes one.
#include "expansion_kit.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>
#include <vector>

#include "drive_font.h"
#include "leo_dd.h"
#include "recomp.h"
#include "librecomp/overlays.hpp"
#include "librecomp/rsp.hpp"
#include "xxHash/xxh3.h"
#include <ultramodern/ultra64.h>
#include <ultramodern/ultramodern.hpp>

extern "C" void ek_entrypoint(uint8_t* rdram, recomp_context* ctx);
extern "C" void osDriveRomInit_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void yield_self_1ms(uint8_t* rdram);

namespace {

// Where the Kit's code is in the image it was recompiled from (tools/stage_kit.py), by the game's LBA of the block it is
// in on the disk (the decomp's tools/extract_baserom.py). main is the entry point's.
struct Overlay {
    uint32_t lba;
    uint32_t rom;
    uint32_t size;
};
constexpr Overlay main_block{ 560, 0x10000000, 0xA2E70 };
constexpr Overlay overlays[] = {
    { 598, 0x100A2E70, 0x0DC40 }, // expansion_kit
    { 602, 0x100B0AB0, 0x2DD10 }, // ovl_i3
    { 613, 0x100DE7C0, 0x07EA0 }, // ovl_i4
    { 615, 0x100E6660, 0x051F0 }, // course_select
    { 617, 0x100EB850, 0x09830 }, // ovl_i6
    { 620, 0x100F5080, 0x07BE0 }, // ending
    { 622, 0x100FCC60, 0x06D80 }, // records
    { 624, 0x101039E0, 0x2F150 }, // ovl_i2
    { 635, 0x10132B30, 0x54780 }, // ovl_i9
    { 655, 0x101872B0, 0x015A0 }, // ovl_i10
    { 656, 0x10188850, 0x42990 }, // course_edit
    { 672, 0x101CB1E0, 0x15920 }, // machine_create
    { 677, 0x101E0B00, 0x1AD50 }, // ead_demo
};

// The block ovl_i11 reads first, which says where main's is, where it goes and where its bss is: the words it takes from
// it, by their index. On the disk main's first 256 bytes are in another order, for LeoBootGame to put back; they are the
// entry point's code, recompiled, which nothing reads as data, so they are left so.
constexpr uint32_t info_lba = 0x341;
constexpr gpr info_ram = (gpr)(int32_t)0x80600000;
constexpr int info_first_lba = 1, info_last_lba = 2, info_code = 3, info_bss = 9, info_bss_end = 10;
constexpr uint32_t kit_entry = 0x806F2800;

// The USA ROM's cartridge_offsets segment, a table of where its data is that the Kit reads (DiskDrive_InitRomSegmentPairs).
constexpr int32_t cartridge_offsets_start = 0x72030, cartridge_offsets_end = 0x72120;

// The runtime's boot: the cartridge's first MB, from its entry point.
constexpr int32_t cartridge_code = (int32_t)0x80067000;
constexpr uint32_t cartridge_code_size = 0x100000;

constexpr gpr os_reset_type = (gpr)(int32_t)0x8000030C;
constexpr gpr os_app_nmi_buffer = (gpr)(int32_t)0x8000031C;
constexpr int32_t warm_start_mark = 0x20DE1529; // ovl_i11's, that it has run since power on

// The disk's code and what follows it, ead_demo's end, are the same on every copy; its writable area isn't.
constexpr uint32_t code_lbas = 684 - main_block.lba;
constexpr uint64_t code_hash = 0x0877914af13f0795ULL;
constexpr char disk_id[] = "EFZE", japanese_disk_id[] = "EFZJ";

// The disk's table from a character to its glyph in the drive's font, and the columns to leave out each side of it (the
// left's in the high 4 bits): two bytes each for the 128 of ASCII.
constexpr gpr glyph_table = (gpr)(int32_t)0x80773A10;
constexpr uint32_t drive_font_start = 0xA0000;
constexpr uint32_t drive_rom = 0x06000000;

std::filesystem::path given_disk;

std::string disk_name(const leo_dd::Disk& disk) {
    return std::string(disk.disk_id().begin(), disk.disk_id().begin() + 4);
}

void zero(uint8_t* rdram, gpr vaddr, uint32_t size) {
    for (uint32_t i = 0; i < size; i++) {
        MEM_B(i, vaddr) = 0;
    }
}

// Reads the game's LBAs into RDRAM as a DMA from the drive does.
bool read_disk(uint8_t* rdram, uint32_t lba, uint32_t n, gpr vaddr) {
    std::vector<uint8_t> data;
    leo_dd::Disk* disk = leo_dd::disk();
    if (disk == nullptr || !disk->read_lbas(lba + leo_dd::sys_lbas, n, data)) {
        return false;
    }
    for (size_t i = 0; i < data.size(); i++) {
        MEM_B(i, vaddr) = (int8_t)data[i];
    }
    return true;
}

[[noreturn]] void fail(const std::string& why) {
    ultramodern::error_handling::message_box(why.c_str());
    ULTRAMODERN_QUICK_EXIT();
}

// The runtime's entry point for the Kit, on the game's first thread.
void start(uint8_t* rdram, recomp_context* ctx) {
    std::string error;
    if (!leo_dd::insert(expansion_kit::disk_path(), expansion_kit::game_id, &error)) {
        fail("The Expansion Kit's disk can't be read: " + error);
    }

    // ovl_i11's.
    leo_dd::set_boot_id(rdram);
    MEM_W(0 * 4, os_app_nmi_buffer) = cartridge_offsets_start;
    MEM_W(1 * 4, os_app_nmi_buffer) = cartridge_offsets_end;
    MEM_W(15 * 4, os_app_nmi_buffer) = warm_start_mark;
    if (!read_disk(rdram, info_lba, 1, info_ram)) {
        fail("The Expansion Kit's disk can't be read.");
    }
    uint32_t first = (uint32_t)MEM_W(info_first_lba * 4, info_ram);
    uint32_t last = (uint32_t)MEM_W(info_last_lba * 4, info_ram);
    gpr code = (gpr)MEM_W(info_code * 4, info_ram);
    gpr bss = (gpr)MEM_W(info_bss * 4, info_ram);
    uint32_t bss_size = (uint32_t)(MEM_W(info_bss_end * 4, info_ram) - MEM_W(info_bss * 4, info_ram));
    if (first != main_block.lba || last <= first || (uint32_t)code != kit_entry || !read_disk(rdram, first, last - first, code)) {
        fail("The Expansion Kit's disk isn't the one this program was made from.");
    }
    zero(rdram, bss, bss_size);
    MEM_W(0, os_reset_type) = 2;

    // LeoBootGame's: from here only the disk's code runs.
    unload_overlays(cartridge_code, cartridge_code_size);
    load_overlays(main_block.rom, (int32_t)code, main_block.size);
    ek_entrypoint(rdram, ctx);
}

} // namespace

namespace expansion_kit {

recomp::GameEntry game_entry(const recomp::GameEntry& usa_game) {
    recomp::GameEntry entry = usa_game;
    entry.display_name = display_name;
    entry.game_id = game_id;
    entry.mod_game_id = mod_game_id;
    entry.entrypoint = start;
    return entry;
}

bool check_disk(const std::filesystem::path& ndd, std::string* error) {
    std::unique_ptr<leo_dd::Disk> disk = leo_dd::Disk::open(ndd, {}, error);
    if (!disk) {
        return false;
    }
    std::string name = disk_name(*disk);
    if (name == japanese_disk_id) {
        *error = "This is the Expansion Kit's disk in Japanese. The one in English is needed.";
        return false;
    }
    std::vector<uint8_t> code;
    if (name != disk_id || !disk->read_lbas(main_block.lba + leo_dd::sys_lbas, code_lbas, code)) {
        *error = "This isn't the F-Zero X Expansion Kit's disk.";
        return false;
    }
    uint64_t hash = XXH3_64bits(code.data(), code.size());
    if (hash != code_hash) {
        fprintf(stderr, "Expansion Kit disk: its code's hash is 0x%016llx\n", (unsigned long long)hash);
        *error = "This is another version of the Expansion Kit's disk, or a bad copy of it. The one in English is needed.";
        return false;
    }
    return true;
}

bool store_disk(const std::filesystem::path& ndd, std::string* error) {
    if (!check_disk(ndd, error)) {
        return false;
    }
    // Beside it first, so that a copy cut short never takes the good one's place.
    std::filesystem::path stored = recomp::get_config_path() / (std::u8string{ game_id } + u8".ndd");
    std::filesystem::path part = stored;
    part += ".part";
    std::error_code ec;
    if (std::filesystem::equivalent(ndd, stored, ec)) {
        return true;
    }
    ec.clear();
    std::filesystem::create_directories(stored.parent_path(), ec);
    std::filesystem::copy_file(ndd, part, std::filesystem::copy_options::overwrite_existing, ec);
    if (!ec) {
        std::filesystem::rename(part, stored, ec);
    }
    if (ec) {
        *error = "The disk couldn't be copied: " + ec.message();
        std::filesystem::remove(part, ec);
        return false;
    }
    return true;
}

void use_disk(const std::filesystem::path& ndd) {
    given_disk = ndd;
}

std::filesystem::path disk_path() {
    return given_disk.empty() ? recomp::get_config_path() / (std::u8string{ game_id } + u8".ndd") : given_disk;
}

bool prepare(const recomp::GameEntry& usa_game, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(disk_path(), ec)) {
        *error = "Load the Expansion Kit's disk first.";
        return false;
    }
    if (!check_disk(disk_path(), error)) {
        return false;
    }
    std::u8string id = game_id;
    if (!recomp::is_rom_valid(id)) {
        std::u8string usa_id = usa_game.game_id;
        if (!recomp::is_rom_valid(usa_id)) {
            // One loaded since the program started is stored but not yet known (recomp::select_rom).
            recomp::check_all_stored_roms();
        }
        if (!recomp::is_rom_valid(usa_id)) {
            *error = "The Expansion Kit plays with the F-Zero X (USA) cartridge. Load its ROM first.";
            return false;
        }
        if (recomp::select_rom(recomp::get_config_path() / usa_game.stored_filename(), id) !=
            recomp::RomValidationError::Good) {
            *error = "The F-Zero X (USA) ROM couldn't be copied for the Expansion Kit.";
            return false;
        }
        recomp::check_all_stored_roms();
    }
    return true;
}

} // namespace expansion_kit

// The start of DiskDrive_LoadOverlay, DiskDrive_LoadOverlayProgressBar and func_800750B0 (s32 startLba, void* vram, s32
// diskSize, s32 bssSize), which then read the block themselves. A block of data has no code to register.
extern "C" void expansion_kit_load_overlay(uint8_t* rdram, recomp_context* ctx) {
    uint32_t lba = (uint32_t)ctx->r4;
    auto overlay = std::find_if(std::begin(overlays), std::end(overlays), [&](const Overlay& o) { return o.lba == lba; });
    if (overlay != std::end(overlays)) {
        load_overlays(overlay->rom, (int32_t)ctx->r5, overlay->size);
    }
}

extern "C" void expansion_kit_osDriveRomInit(uint8_t* rdram, recomp_context* ctx) {
    osDriveRomInit_recomp(rdram, ctx);
}

// func_80768B88(OSPiHandle* handle, OSIoMesg* mb, s32 direction), which queues a DMA for the Kit's disk thread. One from
// the drive's ROM is answered here, its message posted at once; false for any other, which goes on as it was.
extern "C" int expansion_kit_read_drive_rom(uint8_t* rdram, recomp_context* ctx) {
    gpr handle = ctx->r4;
    gpr mb = ctx->r5;
    constexpr int handle_base_address = 0xC;
    constexpr int mb_ret_queue = 0x4, mb_dram_addr = 0x8, mb_dev_addr = 0xC, mb_size = 0x10;
    if (((uint32_t)MEM_W(handle_base_address, handle) & 0x1FFFFFFF) != drive_rom) {
        return 0;
    }

    gpr dram = (gpr)MEM_W(mb_dram_addr, mb);
    uint32_t dev = (uint32_t)MEM_W(mb_dev_addr, mb);
    uint32_t size = (uint32_t)MEM_W(mb_size, mb);
    zero(rdram, dram, size);
    if (dev >= drive_font_start && size == drive_font::glyph_bytes) {
        uint32_t index = (dev - drive_font_start) / drive_font::glyph_bytes;
        for (int c = ' '; c <= '~'; c++) {
            if (MEM_BU(c * 2, glyph_table) == index) {
                int trim = MEM_BU(c * 2 + 1, glyph_table);
                auto glyph = drive_font::draw((char)c, trim >> 4, trim & 0xF);
                for (size_t i = 0; i < glyph.size(); i++) {
                    MEM_B(i, dram) = (int8_t)glyph[i];
                }
                break;
            }
        }
    }
    osSendMesg(rdram, MEM_W(mb_ret_queue, mb), (OSMesg)0, OS_MESG_NOBLOCK);
    ctx->r2 = 0;
    return 1;
}

// The start of func_80742790 and func_807424CC, whether the audio thread has loaded its first banks and its music:
// Game_ThreadEntry calls each until it has.
extern "C" void expansion_kit_wait_audio(uint8_t* rdram, recomp_context*) {
    yield_self_1ms(rdram);
}

// The start of func_80767800, which queues a command for the Kit's disk thread, and first waits for room among the 8.
extern "C" void expansion_kit_wait_disk_queue(uint8_t* rdram, recomp_context*) {
    constexpr gpr taken = (gpr)(int32_t)0x80794E28, queued = (gpr)(int32_t)0x80794E2C;
    while (MEM_W(0, taken) == ((MEM_W(0, queued) + 1) & 7)) {
        yield_self_1ms(rdram);
    }
}
