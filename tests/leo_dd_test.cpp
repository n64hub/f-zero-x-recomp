// The unit test of the Expansion Kit's disk (src/game/leo_dd_disk.cpp), with no runtime: CMake's LeoDDTest
// target, run by ctest or by hand.
//
//     leo_dd_test [<the Kit's .ndd> <its flat image>]
//
// Always: the geometry against libleo's own numbers, and a disk of each type made here (its system area, its
// ID and a pattern in every LBA) read back by LBA, libleo's checks on a read and a write, and a write that
// goes to the save file and back while the .ndd stays as it was; and a file system's wrong checksum, set right. With the two files (from the player's disk;
// tools/stage_kit.py writes the second from the first, build/ek/fzerox-expansion.us.z64dd): every block the
// decomp takes from the disk, read by LBA here, against the flat image, as extract_baserom.py lays it out.
#include "../src/game/leo_dd_disk.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using namespace leo_dd;

namespace {

int failures = 0;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                \
        }                                                                              \
    } while (0)

std::vector<uint8_t> read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
}

void write_file(const std::filesystem::path& path, const std::vector<uint8_t>& data) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(data.data()), data.size());
}

uint8_t pattern(uint32_t lba, uint32_t i) {
    return (uint8_t)(lba * 7 + i * 13 + (i >> 8));
}

// A retail JPN disk of the type, every LBA's bytes the pattern but the system area's and the ID's.
std::vector<uint8_t> make_ndd(uint32_t type) {
    std::vector<uint8_t> ndd(ndd_size);
    for (uint32_t lba = 0; lba < lbas; lba++) {
        uint32_t at = lba_offset(type, lba);
        for (uint32_t i = 0; i < block_size(type, lba); i++) {
            ndd[at + i] = pattern(lba, i);
        }
    }
    for (uint32_t lba : { 0u, 1u, 8u, 9u }) {
        uint8_t* block = &ndd[lba_offset(type, lba)];
        std::memset(block, 0, block_size(type, lba));
        for (uint32_t sector = 0; sector < 85; sector++) {
            uint8_t* sys = block + sector * 0xE8;
            sys[0] = 0xE8, sys[1] = 0x48, sys[2] = 0xD3, sys[3] = 0x16;
            sys[4] = 0x10;
            sys[5] = (uint8_t)(0x10 | type);
        }
    }
    uint8_t* id = &ndd[lba_offset(type, disk_id_lba)];
    std::memcpy(id, "EFZJ", 4);
    id[4] = 0, id[5] = 0, id[6] = 0xFF, id[7] = 0x01;
    return ndd;
}

void test_geometry() {
    // libleo's: LEORAM_BYTE, and the whole disk.
    const uint32_t leoram_byte[] = { 0x024A9DC0, 0x01C226C0, 0x01450F00, 0x00D35680, 0x006CFD40, 0x001DA240, 0 };
    for (uint32_t t = 0; t < disk_types; t++) {
        CHECK(lba_offset(t, lbas) == ndd_size);
        CHECK(lba_offset(t, lbas) - lba_offset(t, ram_start_lba(t)) == leoram_byte[t]);
        CHECK(ram_bytes(t) == leoram_byte[t]);
        CHECK(block_size(t, 0) == 0x4D08); // the system area, zone 0, 85 sectors of 0xE8
        CHECK(block_size(t, lbas) == 0);
    }
    // Type 0's zone 3 (LBAs 0x35A-0x47D) is the second head's zone 2 (LEOVZONE_PZONEHD_TBL 9).
    CHECK(block_size(0, 0x359) == 0x4510);
    CHECK(block_size(0, 0x35A) == 0x4510);
    CHECK(block_size(0, 0x47E) == 0x47B8);
}

void test_disk(const std::filesystem::path& dir, uint32_t type) {
    std::filesystem::path ndd_path = dir / ("type" + std::to_string(type) + ".ndd");
    std::filesystem::path save = dir / ("type" + std::to_string(type) + ".disk.bin");
    std::filesystem::remove(save);
    std::vector<uint8_t> ndd = make_ndd(type);
    write_file(ndd_path, ndd);

    Options options;
    options.save_path = save;
    std::string error;
    auto disk = Disk::open(ndd_path, options, &error);
    CHECK(disk != nullptr);
    if (!disk) {
        std::fprintf(stderr, "type %u: %s\n", type, error.c_str());
        return;
    }
    CHECK(disk->type() == type);
    CHECK(std::memcmp(disk->disk_id().data(), "EFZJ", 4) == 0);
    CHECK(disk->disk_id()[7] == 0x01);

    // Runs across every zone boundary of the type.
    std::vector<uint8_t> data;
    for (uint32_t lba : { 30u, 0x123u, 0x47Du, 0x7A1u, 0xC0Du, 0x10DAu }) {
        CHECK(disk->read_lbas(lba, 2, data));
        CHECK(data.size() == block_size(type, lba) + block_size(type, lba + 1));
        bool same = true;
        for (uint32_t i = 0; i < block_size(type, lba); i++) {
            same &= data[i] == pattern(lba, i);
        }
        for (uint32_t i = 0; i < block_size(type, lba + 1); i++) {
            same &= data[block_size(type, lba) + i] == pattern(lba + 1, i);
        }
        CHECK(same);
    }
    CHECK(!disk->read_lbas(lbas - 1, 2, data));

    // libleo's checks, on the game's LBAs.
    uint32_t bytes = 0;
    CHECK(disk->leo_check_read(0, 1, &bytes) == error_good && bytes == block_size(type, sys_lbas));
    CHECK(disk->leo_check_read(game_lbas - 1, 1, &bytes) == error_good);
    CHECK(disk->leo_check_read(game_lbas - 1, 2, &bytes) == error_lba_out_of_range);
    CHECK(disk->leo_check_read(game_lbas, 0, &bytes) == error_lba_out_of_range);
    CHECK(disk->leo_check_read(0x10000, 1, &bytes) == error_lba_out_of_range);
    uint32_t game_ram = ram_start_lba(type) - sys_lbas;
    CHECK(disk->leo_check_write(game_ram - 1, 1, &bytes) == error_write_protect);
    if (type < 6) {
        CHECK(disk->leo_check_write(game_ram, 2, &bytes) == error_good);
        CHECK(bytes == block_size(type, game_ram + sys_lbas) + block_size(type, game_ram + sys_lbas + 1));
    }
    int32_t n = 0, total = 0;
    CHECK(disk->leo_lba_to_byte(0, game_lbas, &total) == error_good);
    CHECK(uint32_t(total) == ndd_size - lba_offset(type, sys_lbas));
    CHECK(disk->leo_lba_to_byte(0, game_lbas + 1, &total) == error_lba_out_of_range);
    CHECK(disk->leo_byte_to_lba(0, 0, &n) == error_good && n == 0);
    CHECK(disk->leo_byte_to_lba(0, 1, &n) == error_good && n == 1);
    CHECK(disk->leo_byte_to_lba(0, block_size(type, sys_lbas) + 1, &n) == error_good && n == 2);
    CHECK(disk->leo_lba_to_byte(100, 50, &total) == error_good);
    CHECK(disk->leo_byte_to_lba(100, total, &n) == error_good && n == 50);

    if (type == 6) {
        CHECK(!disk->write_lbas(lbas - 1, 1, data.data(), block_size(type, lbas - 1)));
        return;
    }

    // A write: below the writable area it is refused, in it it reads back at once, is in the save file a moment
    // later, and reads back from it on the next open; the .ndd is as it was.
    uint32_t ram = ram_start_lba(type);
    std::vector<uint8_t> below(block_size(type, ram - 1), 0xAA);
    CHECK(!disk->write_lbas(ram - 1, 1, below.data(), below.size()));
    uint32_t lba = ram + 3;
    std::vector<uint8_t> written(block_size(type, lba) + block_size(type, lba + 1));
    for (size_t i = 0; i < written.size(); i++) {
        written[i] = (uint8_t)(0x5A ^ i);
    }
    CHECK(disk->write_lbas(lba, 2, written.data(), written.size()));
    CHECK(!disk->write_lbas(lba, 2, written.data(), written.size() - 1));
    CHECK(disk->read_lbas(lba, 2, data) && data == written);
    CHECK(disk->read_lbas(lba - 1, 1, data) && data[0] == pattern(lba - 1, 0));

    if (type == 4) {
        // The saver writes it alone, after save_delay.
        auto start = std::chrono::steady_clock::now();
        while (!std::filesystem::exists(save) && std::chrono::steady_clock::now() - start < std::chrono::seconds(10)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        CHECK(std::filesystem::exists(save));
    }
    disk.reset();
    CHECK(std::filesystem::exists(save));
    CHECK(std::filesystem::file_size(save) == ram_bytes(type));
    CHECK(read_file(ndd_path) == ndd);

    disk = Disk::open(ndd_path, options, &error);
    CHECK(disk != nullptr);
    if (disk) {
        CHECK(disk->read_lbas(lba, 2, data) && data == written);
        CHECK(disk->read_lbas(lba + 2, 1, data) && data[5] == pattern(lba + 2, 5));
        disk.reset();
    }

    // A save file of another size isn't the disk's: it isn't opened, nor written over.
    std::vector<uint8_t> wrong(100, 1);
    write_file(save, wrong);
    disk = Disk::open(ndd_path, options, &error);
    CHECK(disk == nullptr);
    CHECK(read_file(save) == wrong);

    std::filesystem::remove(save);
    std::filesystem::remove(ndd_path);
}

// The words of three LBAs exclusive-or'd, 0 when the file system's checksum in them is right.
uint32_t volume_sum(Disk& disk, uint32_t lba) {
    std::vector<uint8_t> data;
    CHECK(disk.read_lbas(lba, 3, data));
    uint32_t sum = 0;
    for (size_t i = 0; i + 4 <= data.size(); i += 4) {
        sum ^= uint32_t(data[i]) << 24 | uint32_t(data[i + 1]) << 16 | uint32_t(data[i + 2]) << 8 | data[i + 3];
    }
    return sum;
}

// A file system whose checksum is wrong: set right in the .ndd's area and its backup, left alone in a save file's.
void test_checksum(const std::filesystem::path& dir) {
    constexpr uint32_t type = 3;
    std::filesystem::path ndd_path = dir / "volume.ndd";
    std::filesystem::path save = dir / "volume.disk.bin";
    std::vector<uint8_t> ndd = make_ndd(type);
    uint32_t ram = ram_start_lba(type);
    for (uint32_t lba : { ram, ram + 3 }) {
        std::memcpy(&ndd[lba_offset(type, lba)], "64dd-Multi", 10);
    }
    ndd[lba_offset(type, ram) + 0x1235] ^= 0x0F;
    write_file(ndd_path, ndd);

    Options options;
    options.save_path = save;
    std::string error;
    auto disk = Disk::open(ndd_path, options, &error);
    CHECK(disk != nullptr);
    if (disk) {
        CHECK(volume_sum(*disk, ram) == 0);
        CHECK(volume_sum(*disk, ram + 3) == 0);
        std::vector<uint8_t> data;
        CHECK(disk->read_lbas(ram, 1, data) && data[0x1235] == (pattern(ram, 0x1235) ^ 0x0F));
        data[0x1235] ^= 0xF0;
        CHECK(disk->write_lbas(ram, 1, data.data(), data.size()));
        disk.reset();
    }
    disk = Disk::open(ndd_path, options, &error);
    CHECK(disk != nullptr);
    if (disk) {
        CHECK(volume_sum(*disk, ram) == 0x00F00000);
        CHECK(volume_sum(*disk, ram + 3) == 0);
        disk.reset();
    }
    CHECK(read_file(ndd_path) == ndd);
    std::filesystem::remove(save);
    std::filesystem::remove(ndd_path);
}

void test_not_ndd(const std::filesystem::path& dir) {
    std::filesystem::path path = dir / "short.ndd";
    write_file(path, std::vector<uint8_t>(1000));
    std::string error;
    CHECK(Disk::open(path, {}, &error) == nullptr && !error.empty());
    write_file(path, std::vector<uint8_t>(ndd_size));
    CHECK(Disk::open(path, {}, &error) == nullptr && !error.empty());
    std::filesystem::remove(path);
}

// extract_baserom.py's walk: each block (a start LBA, the game's, and a size) is its LBAs' bytes cut to the size,
// one after the other; the first, the main block, with its first 256 bytes permuted (leo_decode).
void test_flat_image(const std::filesystem::path& ndd_path, const std::filesystem::path& flat_path) {
    std::string error;
    auto disk = Disk::open(ndd_path, {}, &error);
    CHECK(disk != nullptr);
    if (!disk) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return;
    }
    std::printf("the Kit's disk: type %u, ID %.4s, writable area %u bytes from LBA %u\n", disk->type(),
                (const char*)disk->disk_id().data(), ram_bytes(disk->type()), ram_start_lba(disk->type()));

    CHECK(volume_sum(*disk, ram_start_lba(disk->type())) == 0);
    CHECK(volume_sum(*disk, ram_start_lba(disk->type()) + 3) == 0);

    struct Block {
        uint32_t lba, size;
    };
    std::vector<Block> blocks = { { 560, 0x80795670 - 0x806F2800 } };
    const uint32_t overlays[13] = { 598, 602, 613, 615, 617, 620, 622, 624, 635, 655, 656, 672, 677 };
    const uint32_t overlay_vram[13][2] = {
        { 0x80025C00, 0x80033840 }, { 0x8003F2E0, 0x8006CFF0 }, { 0x8006F1B0, 0x80077050 }, { 0x80077080, 0x8007C270 },
        { 0x8007C2B0, 0x80085AE0 }, { 0x800927C0, 0x8009A3A0 }, { 0x8009B170, 0x800A1EF0 }, { 0x800A20A0, 0x800D11F0 },
        { 0x800D6D90, 0x8012B510 }, { 0x8012B520, 0x8012CAC0 }, { 0x800D6D90, 0x80119720 }, { 0x8012B520, 0x80140E40 },
        { 0x800D6D90, 0x800F1AE0 },
    };
    for (int i = 0; i < 13; i++) {
        blocks.push_back({ overlays[i], overlay_vram[i][1] - overlay_vram[i][0] });
    }
    blocks.push_back({ 684, 0x20920 });
    blocks.push_back({ 692, 0x14E40 });
    for (uint32_t b = 800; b <= 811; b++) {
        blocks.push_back({ b, 0x7E0 });
    }
    for (uint32_t b = 834; b <= 845; b++) {
        blocks.push_back({ b, 0x3FC0 });
    }
    blocks.push_back({ 1000, 0x59F0 });
    blocks.push_back({ 1002, 0x3CF0 });
    blocks.push_back({ 1004, 0x1D9BDF0 });

    std::vector<uint8_t> flat;
    std::vector<uint8_t> data;
    for (size_t b = 0; b < blocks.size(); b++) {
        uint32_t lba = blocks[b].lba + sys_lbas;
        int32_t n = 0;
        CHECK(disk->leo_byte_to_lba(blocks[b].lba, blocks[b].size, &n) == error_good);
        CHECK(disk->read_lbas(lba, n, data));
        data.resize(blocks[b].size);
        if (b == 0) {
            std::vector<uint8_t> decoded = data;
            for (int i = 0; i < 256; i++) {
                decoded[(i * 17) % 256] = data[i];
            }
            data = decoded;
        }
        flat.insert(flat.end(), data.begin(), data.end());
    }
    std::vector<uint8_t> expected = read_file(flat_path);
    CHECK(flat.size() == expected.size());
    CHECK(flat == expected);
    if (flat == expected) {
        std::printf("%zu bytes by LBA match the flat image\n", flat.size());
    }
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "leo_dd_test";
    std::filesystem::create_directories(dir);

    test_geometry();
    test_not_ndd(dir);
    test_checksum(dir);
    for (uint32_t type = 0; type < disk_types; type++) {
        std::printf("a disk of type %u\n", type);
        std::fflush(stdout);
        test_disk(dir, type);
    }

    if (argc == 3 && std::filesystem::exists(argv[1]) && std::filesystem::exists(argv[2])) {
        test_flat_image(argv[1], argv[2]);
    } else {
        std::printf("no .ndd and flat image given: the test against the Kit's disk is skipped\n");
    }

    std::filesystem::remove_all(dir);
    if (failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    std::printf("leo_dd: all checks passed\n");
    return 0;
}
