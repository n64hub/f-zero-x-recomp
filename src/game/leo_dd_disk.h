// The Expansion Kit's 64DD disk as the leo library sees it, with no runtime in it, so a unit test
// (tests/leo_dd_test.cpp) links it alone. src/game/leo_dd.cpp answers the Kit's Leo* calls with it.
//
// A disk is the player's .ndd, opened read only, plus a save file of its writable area (the "RAM" LBAs, from
// the disk type to the end of the disk; leo_tbl.c's LEORAM_START_LBA and LEORAM_BYTE). That area is held in
// memory, read from the .ndd and then from the save file when there is one, and laid over the disk's reads.
// A write goes to it and, a moment after the last one, to the save file, as the runtime writes SRAM. The
// .ndd is never written.
//
// The English disk's file system has its checksum wrong as it comes, in the management area and in its backup, by
// the J in EFZJ becoming an E in its three entries' game code. The Kit takes that for a save that was cut short: it
// says so and waits for A before it writes the checksum again. So the checksum is set right in the area read from
// the .ndd; a save file's is left as it is, since there it can mean what the Kit says.
//
// LBAs here are absolute, as the drive counts them: the leo library's calls take an LBA 24 lower (its
// system area, LBAs 0-23, is not the game's), so Disk's leo_* functions take that one and add 24 as
// libleo does. The geometry (how many bytes each LBA holds, by disk type and zone) is the decomp's leo_tbl.c,
// and an .ndd keeps each LBA's bytes in LBA order, so an LBA's offset is the sum of the sizes before it.
#pragma once

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace leo_dd {

constexpr uint32_t sys_lbas = 24;           // LBAs 0-23, the drive's own; libleo adds this to the game's
constexpr uint32_t game_lbas = 4292;        // NUM_LBAS, the game's LBAs 0-4291
constexpr uint32_t lbas = sys_lbas + game_lbas;
constexpr uint32_t ndd_size = 0x3DEC800;    // an .ndd: every LBA's bytes, in LBA order
constexpr uint32_t disk_types = 7;
constexpr uint32_t disk_id_size = 32;       // LEODiskID
constexpr uint32_t disk_id_lba = 14;        // and 15, a copy

// libleo's errors, the sense its manager posts.
enum : int32_t {
    error_good = 0,
    error_incompatible_medium = 11,
    error_unrecovered_read = 23,
    error_lba_out_of_range = 32,
    error_write_protect = 33,
    error_medium_not_present = 42,
};

// Bytes in an LBA (absolute) of a disk of the type; 0 past the disk.
uint32_t block_size(uint32_t type, uint32_t lba);
// Where an LBA (absolute) starts in an .ndd.
uint32_t lba_offset(uint32_t type, uint32_t lba);
// The writable area: its first LBA (absolute) and its size in bytes. Type 6 has none.
uint32_t ram_start_lba(uint32_t type);
uint32_t ram_bytes(uint32_t type);

// Writes the save file. The default writes a temporary file beside it and renames it over the old one;
// leo_dd.cpp passes the runtime's, which keeps a backup as SRAM's saves do.
using SaveWriter = std::function<bool(const std::filesystem::path& path, const std::vector<uint8_t>& data)>;
bool write_file_replacing(const std::filesystem::path& path, const std::vector<uint8_t>& data);

struct Options {
    std::filesystem::path save_path;           // the writable area's save file; empty keeps writes in memory
    SaveWriter save_writer = write_file_replacing;
    std::chrono::milliseconds save_delay{ 1000 }; // quiet after a write before the save file is written
    std::chrono::milliseconds save_delay_max{ 5000 }; // and the most a run of writes holds it back
};

class Disk {
public:
    // Opens the .ndd, reads its system area (the disk type) and its disk ID. nullptr, with why in error, when
    // the file isn't an .ndd or its system area isn't a retail disk's.
    static std::unique_ptr<Disk> open(const std::filesystem::path& ndd, Options options, std::string* error);
    ~Disk(); // writes what is unsaved

    uint32_t type() const { return type_; }
    const std::array<uint8_t, disk_id_size>& disk_id() const { return disk_id_; }

    // Bytes of n LBAs from lba (absolute), the writable area's from memory. False past the disk.
    bool read_lbas(uint32_t lba, uint32_t n, std::vector<uint8_t>& out);
    // n LBAs' bytes to lba (absolute), all inside the writable area. False otherwise, writing nothing.
    bool write_lbas(uint32_t lba, uint32_t n, const uint8_t* data, size_t size);

    // libleo's calls, on the game's LBAs (absolute minus 24). Each returns libleo's error.
    // LeoReadWrite's checks (leoread.c, leowrite.c): bytes is the run's size.
    int32_t leo_check_read(uint32_t lba, uint32_t n, uint32_t* bytes) const;
    int32_t leo_check_write(uint32_t lba, uint32_t n, uint32_t* bytes) const;
    int32_t leo_lba_to_byte(int32_t start_lba, uint32_t n, int32_t* bytes) const;  // lbatobyte.c
    int32_t leo_byte_to_lba(int32_t start_lba, uint32_t nbytes, int32_t* n) const; // bytetolba.c

    // Writes the save file now if a write is unsaved.
    bool flush();

private:
    Disk() = default;
    void saver_main();

    uint32_t type_ = 0;
    std::array<uint8_t, disk_id_size> disk_id_{};
    Options options_;

    std::mutex file_mutex_;
    std::ifstream file_;

    std::mutex ram_mutex_;
    std::vector<uint8_t> ram_; // the writable area, from ram_start_lba(type_)
    bool dirty_ = false;
    std::chrono::steady_clock::time_point first_unsaved_, last_write_;

    std::mutex saver_mutex_;
    std::condition_variable saver_cv_;
    bool stopping_ = false;
    std::thread saver_;
};

} // namespace leo_dd
