// The Expansion Kit's 64DD drive, answered natively: the Kit's Leo* calls (its leo library, lib/fzerox
// src/leo/lib) are hooked at their start in the Kit's toml to the leo_dd_* functions here, which do what the
// call asks of the disk (leo_dd_disk.h) at once. The drive's hardware (its registers from 0x05000500 and its
// interrupt) isn't emulated, and libleo's manager thread doesn't run.
//
// Each command call fills its command block's header as libleo does, then the result where libleo's manager
// leaves it (status, sense, rw_bytes, the time), and posts the sense to the call's queue when it has one
// (LEO_CONTROL_POST), as leocmdex.c does after the command, with the drive's lock let go: a post can hand the
// CPU to a game thread of higher priority, which may call the drive itself. The post doesn't block: the caller
// waits on that queue next, and libleo's manager would block on a full queue the caller can't empty. A hook
// rather than a stub keeps each function in the Kit's function table, which mfs_handlers.c calls LeoSeek,
// LeoSpdlMotor, LeoReadRTC, LeoSetRTC, LeoModeSelectAsync and LeoRezero through.
//
// The Kit's toml hooks each of these functions (by its name in the Kit's symbols) with
//     text = "{ void leo_dd_<name>(uint8_t*, recomp_context*); leo_dd_<name>(rdram, ctx); return; }"
// and LeoFault_LoadFontSet with "{ return; }": it copies the error screen's font from the drive's ROM (DMA from
// LeoGetKAdr's address), which the runtime has none of and never posts the DMA for.
#include "leo_dd.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <mutex>
#include <vector>

#include "recomp.h"
#include "librecomp/files.hpp"
#include "librecomp/game.hpp"
#include <ultramodern/ultra64.h>

namespace {

std::mutex drive_mutex;
std::unique_ptr<leo_dd::Disk> drive;

// LEOCmd (PR/leo.h): the header, then the command's data.
constexpr int32_t cmd_command = 0x0, cmd_reserve1 = 0x1, cmd_control = 0x2, cmd_reserve3 = 0x3, cmd_status = 0x4,
                  cmd_sense = 0x5, cmd_post = 0x8, cmd_data = 0xC;
constexpr int32_t rw_lba = cmd_data + 0x0, rw_xfer_blks = cmd_data + 0x4, rw_buff_ptr = cmd_data + 0x8,
                  rw_bytes = cmd_data + 0xC;

// PR/leoappli.h, PR/leo.h.
constexpr uint8_t command_rezero = 0x04, command_read = 0x05, command_write = 0x06, command_seek = 0x07,
                  command_start_stop = 0x08, command_mode_select = 0x0B, command_read_disk_id = 0x0C,
                  command_read_timer = 0x0D, command_set_timer = 0x0E;
constexpr uint8_t control_post = 0x80, control_start = 0x01, control_stby = 0x02, control_brake = 0x04;
constexpr uint8_t status_good = 0x00, status_check_condition = 0x02;
constexpr int32_t motor_active = 0, motor_standby = 1, motor_brake = 4;
constexpr uint32_t lba_max = 4291;
constexpr uint32_t capacity_total = 0x3D78F40;
constexpr int32_t os_read = 0;
constexpr gpr leo_boot_id = (gpr)(int32_t)0x800001A0;

gpr stack_arg(uint8_t* rdram, recomp_context* ctx, int index) {
    return (gpr)(int32_t)MEM_W(index * 4, ctx->r29);
}

// The header libleo's call fills before handing the block to its manager.
void fill_header(uint8_t* rdram, gpr cmd, uint8_t command, uint8_t control, gpr mq) {
    MEM_B(cmd_command, cmd) = command;
    MEM_B(cmd_reserve1, cmd) = 0;
    if (mq != 0) {
        control |= control_post;
        MEM_W(cmd_post, cmd) = (int32_t)mq;
    }
    MEM_B(cmd_control, cmd) = control;
    MEM_B(cmd_reserve3, cmd) = 0;
}

// The command's end: its status and sense, then the sense to its queue.
void finish(uint8_t* rdram, gpr cmd, int32_t sense) {
    MEM_B(cmd_status, cmd) = sense == leo_dd::error_good ? status_good : status_check_condition;
    MEM_B(cmd_sense, cmd) = (int8_t)sense;
    if (MEM_BU(cmd_control, cmd) & control_post) {
        osSendMesg(rdram, MEM_W(cmd_post, cmd), (OSMesg)sense, OS_MESG_NOBLOCK);
    }
}

// Bytes to and from RDRAM, whose words are the host's: a word at a time where the address is aligned.
void to_rdram(uint8_t* rdram, gpr vaddr, const uint8_t* src, size_t n) {
    size_t i = 0;
    for (; i < n && ((vaddr + i) & 3) != 0; i++) {
        MEM_B(i, vaddr) = (int8_t)src[i];
    }
    for (; i + 4 <= n; i += 4) {
        MEM_W(i, vaddr) = (int32_t)((uint32_t)src[i] << 24 | (uint32_t)src[i + 1] << 16 | (uint32_t)src[i + 2] << 8 |
                                    (uint32_t)src[i + 3]);
    }
    for (; i < n; i++) {
        MEM_B(i, vaddr) = (int8_t)src[i];
    }
}

void from_rdram(uint8_t* rdram, gpr vaddr, uint8_t* dst, size_t n) {
    for (size_t i = 0; i < n; i++) {
        dst[i] = MEM_BU(i, vaddr);
    }
}

uint8_t bcd(int value) {
    return (uint8_t)(((value / 10) % 10) << 4 | (value % 10));
}

bool inserted() {
    std::lock_guard lock{ drive_mutex };
    return drive != nullptr;
}

// A command that only says it is done: the disk is always spinning and on track here.
void done(uint8_t* rdram, recomp_context* ctx, gpr cmd, uint8_t command, uint8_t control, gpr mq) {
    if (cmd != 0) {
        fill_header(rdram, cmd, command, control, mq);
        finish(rdram, cmd, inserted() ? leo_dd::error_good : leo_dd::error_medium_not_present);
    }
    ctx->r2 = 0;
}

} // namespace

namespace leo_dd {

std::filesystem::path save_path(const std::u8string& game_id) {
    return recomp::get_config_path() / u8"saves" / (game_id + u8".disk.bin");
}

bool insert(const std::filesystem::path& ndd, const std::u8string& game_id, std::string* error) {
    Options options;
    options.save_path = save_path(game_id);
    options.save_writer = [](const std::filesystem::path& path, const std::vector<uint8_t>& data) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        {
            std::ofstream out = recomp::open_output_file_with_backup(path, std::ios_base::binary);
            out.write(reinterpret_cast<const char*>(data.data()), data.size());
            if (!out.good()) {
                return false;
            }
        }
        return recomp::finalize_output_file_with_backup(path);
    };
    std::unique_ptr<Disk> opened = Disk::open(ndd, std::move(options), error);
    std::lock_guard lock{ drive_mutex };
    drive = std::move(opened);
    return drive != nullptr;
}

void eject() {
    std::unique_ptr<Disk> old;
    {
        std::lock_guard lock{ drive_mutex };
        old = std::move(drive);
    }
    // Its destructor writes what is unsaved.
}

Disk* disk() {
    std::lock_guard lock{ drive_mutex };
    return drive.get();
}

void set_boot_id(uint8_t* rdram) {
    std::lock_guard lock{ drive_mutex };
    if (drive) {
        to_rdram(rdram, leo_boot_id, drive->disk_id().data(), disk_id_size);
    }
}

} // namespace leo_dd

// The managers (createleomanager.c and its JPN and any-country ones): the drive is ready once a disk is in.
extern "C" void leo_dd_LeoCreateLeoManager(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = leo_dd::error_good;
}
extern "C" void leo_dd_LeoCJCreateLeoManager(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = leo_dd::error_good;
}
extern "C" void leo_dd_LeoCACreateLeoManager(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = leo_dd::error_good;
}

// LeoDriveExist: a retail drive (1; the Kit's sys_main.c takes 2 for a development one).
extern "C" void leo_dd_LeoDriveExist(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = 1;
}

extern "C" void leo_dd_LeoReset(uint8_t* rdram, recomp_context* ctx) {}

extern "C" void leo_dd_LeoResetClear(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = leo_dd::error_good;
}

extern "C" void leo_dd_LeoClearQueue(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = leo_dd::error_good;
}

// LeoReadWrite(LEOCmd* cmdBlock, s32 direction, u32 LBA, void* vAddr, u32 nLBAs, OSMesgQueue* mq).
extern "C" void leo_dd_LeoReadWrite(uint8_t* rdram, recomp_context* ctx) {
    gpr cmd = ctx->r4;
    bool read = (int32_t)ctx->r5 == os_read;
    uint32_t lba = (uint32_t)ctx->r6;
    gpr vaddr = ctx->r7;
    uint32_t n = (uint32_t)stack_arg(rdram, ctx, 4);
    gpr mq = stack_arg(rdram, ctx, 5);

    fill_header(rdram, cmd, read ? command_read : command_write, 0, mq);
    MEM_W(rw_lba, cmd) = (int32_t)lba;
    MEM_W(rw_xfer_blks, cmd) = (int32_t)n;
    MEM_W(rw_buff_ptr, cmd) = (int32_t)vaddr;
    MEM_W(rw_bytes, cmd) = 0;

    int32_t sense = leo_dd::error_medium_not_present;
    std::unique_lock lock{ drive_mutex };
    if (drive) {
        uint32_t bytes = 0;
        sense = read ? drive->leo_check_read(lba, n, &bytes) : drive->leo_check_write(lba, n, &bytes);
        if (sense == leo_dd::error_good && n != 0) {
            std::vector<uint8_t> data;
            if (read) {
                if (drive->read_lbas(lba + leo_dd::sys_lbas, n, data)) {
                    to_rdram(rdram, vaddr, data.data(), data.size());
                } else {
                    sense = leo_dd::error_unrecovered_read;
                }
            } else {
                data.resize(bytes);
                from_rdram(rdram, vaddr, data.data(), data.size());
                if (!drive->write_lbas(lba + leo_dd::sys_lbas, n, data.data(), data.size())) {
                    sense = leo_dd::error_write_protect;
                }
            }
            if (sense == leo_dd::error_good) {
                MEM_W(rw_bytes, cmd) = (int32_t)bytes;
            }
        }
    }
    lock.unlock();
    finish(rdram, cmd, sense);
    ctx->r2 = 0;
}

// LeoReadDiskID(LEOCmd* cmdBlock, LEODiskID* vaddr, OSMesgQueue* mq): the 32 bytes at the start of LBA 14.
extern "C" void leo_dd_LeoReadDiskID(uint8_t* rdram, recomp_context* ctx) {
    gpr cmd = ctx->r4;
    gpr vaddr = ctx->r5;
    fill_header(rdram, cmd, command_read_disk_id, 0, ctx->r6);
    MEM_W(cmd_data, cmd) = (int32_t)vaddr;

    int32_t sense = leo_dd::error_medium_not_present;
    {
        std::lock_guard lock{ drive_mutex };
        if (drive) {
            to_rdram(rdram, vaddr, drive->disk_id().data(), leo_dd::disk_id_size);
            sense = leo_dd::error_good;
        }
    }
    finish(rdram, cmd, sense);
    ctx->r2 = 0;
}

// LeoReadRTC(LEOCmd* cmdBlock, OSMesgQueue* mq): the drive's clock is the computer's, in local time, as
// LEODiskTime's BCD (leotimer.c: the century from the year, 19 from 96).
extern "C" void leo_dd_LeoReadRTC(uint8_t* rdram, recomp_context* ctx) {
    gpr cmd = ctx->r4;
    if (cmd != 0) {
        fill_header(rdram, cmd, command_read_timer, 0, ctx->r5);
        std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        uint8_t yearlo = bcd(local.tm_year % 100);
        MEM_B(cmd_data + 0, cmd) = 0;
        MEM_B(cmd_data + 1, cmd) = (int8_t)(yearlo >= 0x96 ? 0x19 : 0x20);
        MEM_B(cmd_data + 2, cmd) = (int8_t)yearlo;
        MEM_B(cmd_data + 3, cmd) = (int8_t)bcd(local.tm_mon + 1);
        MEM_B(cmd_data + 4, cmd) = (int8_t)bcd(local.tm_mday);
        MEM_B(cmd_data + 5, cmd) = (int8_t)bcd(local.tm_hour);
        MEM_B(cmd_data + 6, cmd) = (int8_t)bcd(local.tm_min);
        MEM_B(cmd_data + 7, cmd) = (int8_t)bcd(std::min(local.tm_sec, 59));
        finish(rdram, cmd, leo_dd::error_good);
    }
    ctx->r2 = 0;
}

// LeoSetRTC(LEOCmd* cmdBlock, LEODiskTime* RTCdata, OSMesgQueue* mq): the computer's clock isn't the Kit's to
// set, so it is done and nothing changes.
extern "C" void leo_dd_LeoSetRTC(uint8_t* rdram, recomp_context* ctx) {
    gpr cmd = ctx->r4;
    if (cmd != 0) {
        fill_header(rdram, cmd, command_set_timer, 0, ctx->r6);
        finish(rdram, cmd, leo_dd::error_good);
    }
    ctx->r2 = 0;
}

// LeoSpdlMotor(LEOCmd* cmdBlock, LEOSpdlMode mode, OSMesgQueue* mq).
extern "C" void leo_dd_LeoSpdlMotor(uint8_t* rdram, recomp_context* ctx) {
    int32_t mode = (int32_t)ctx->r5;
    uint8_t control = mode == motor_active    ? control_start
                      : mode == motor_standby ? control_stby
                      : mode == motor_brake   ? control_brake
                                              : 0;
    done(rdram, ctx, ctx->r4, command_start_stop, control, ctx->r6);
}

// LeoSeek(LEOCmd* cmdBlock, u32 lba, OSMesgQueue* mq).
extern "C" void leo_dd_LeoSeek(uint8_t* rdram, recomp_context* ctx) {
    if (ctx->r4 != 0) {
        MEM_W(cmd_data, ctx->r4) = (int32_t)ctx->r5;
    }
    done(rdram, ctx, ctx->r4, command_seek, 0, ctx->r6);
}

// LeoRezero(LEOCmd* cmdBlock, OSMesgQueue* mq).
extern "C" void leo_dd_LeoRezero(uint8_t* rdram, recomp_context* ctx) {
    done(rdram, ctx, ctx->r4, command_rezero, 0, ctx->r5);
}

// LeoModeSelectAsync(LEOCmd* cmdBlock, u32 standby, u32 sleep, OSMesgQueue* mq): the motor's timers, which
// nothing here keeps.
extern "C" void leo_dd_LeoModeSelectAsync(uint8_t* rdram, recomp_context* ctx) {
    gpr cmd = ctx->r4;
    if (cmd != 0) {
        MEM_B(cmd_data + 0, cmd) = 0;
        MEM_B(cmd_data + 1, cmd) = 0;
        MEM_B(cmd_data + 2, cmd) = (int8_t)ctx->r5;
        MEM_B(cmd_data + 3, cmd) = (int8_t)ctx->r6;
        MEM_W(cmd_data + 4, cmd) = 0;
    }
    done(rdram, ctx, cmd, command_mode_select, 0, ctx->r7);
}

// LeoTestUnitReady(LEOStatus* status): no bits (a disk is in, the head out, the spindle turning), or
// MEDIUM_NOT_PRESENT with none in.
extern "C" void leo_dd_LeoTestUnitReady(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard lock{ drive_mutex };
    MEM_B(0, ctx->r4) = 0;
    ctx->r2 = drive ? leo_dd::error_good : leo_dd::error_medium_not_present;
}

// LeoReadCapacity(LEOCapacity* cmdBlock, s32 dir): readcapacity.c's, for the disk's type.
extern "C" void leo_dd_LeoReadCapacity(uint8_t* rdram, recomp_context* ctx) {
    gpr cap = ctx->r4;
    std::lock_guard lock{ drive_mutex };
    uint32_t type = drive ? drive->type() : 0;
    if ((int32_t)ctx->r5 != os_read) {
        MEM_W(0, cap) = (int32_t)(leo_dd::ram_start_lba(type) - leo_dd::sys_lbas);
        MEM_W(4, cap) = (int32_t)lba_max;
        MEM_W(8, cap) = (int32_t)leo_dd::ram_bytes(type);
    } else {
        MEM_W(0, cap) = 0;
        MEM_W(4, cap) = (int32_t)lba_max;
        MEM_W(8, cap) = (int32_t)capacity_total;
    }
    ctx->r2 = leo_dd::error_good;
}

// LeoLBAToByte(s32 startlba, u32 nlbas, s32* bytes).
extern "C" void leo_dd_LeoLBAToByte(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard lock{ drive_mutex };
    if (!drive) {
        ctx->r2 = leo_dd::error_medium_not_present;
        return;
    }
    int32_t bytes = 0;
    int32_t err = drive->leo_lba_to_byte((int32_t)ctx->r4, (uint32_t)ctx->r5, &bytes);
    if (err == leo_dd::error_good) {
        MEM_W(0, ctx->r6) = bytes;
    }
    ctx->r2 = err;
}

// LeoByteToLBA(s32 startlba, u32 nbytes, s32* lba).
extern "C" void leo_dd_LeoByteToLBA(uint8_t* rdram, recomp_context* ctx) {
    std::lock_guard lock{ drive_mutex };
    if (!drive) {
        ctx->r2 = leo_dd::error_medium_not_present;
        return;
    }
    int32_t n = 0;
    int32_t err = drive->leo_byte_to_lba((int32_t)ctx->r4, (uint32_t)ctx->r5, &n);
    if (err == leo_dd::error_good) {
        MEM_W(0, ctx->r6) = n;
    }
    ctx->r2 = err;
}
