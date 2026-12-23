// The Expansion Kit's 64DD disk (leo_dd_disk.h says what it is). The tables are the decomp's leo_tbl.c, the
// system area's layout its leo_internal.h (leo_sys_form) and leocmdex.c's leoRead_system_area, and the checks
// on a read, a write and the LBA and byte counts its leoread.c, leowrite.c, lbatobyte.c and bytetolba.c.
#include "leo_dd_disk.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace leo_dd {

namespace {

// leo_tbl.c: the bytes in a block of each zone (LEOBYTE_TBL2), the last LBA + 1 of each of a type's 16
// virtual zones (LEOVZONE_TBL) and the physical zone each lies on (LEOVZONE_PZONEHD_TBL, 8-15 the second head's
// zones 1-8).
constexpr uint16_t byte_tbl[9] = { 0x4D08, 0x47B8, 0x4510, 0x3FC0, 0x3A70, 0x3520, 0x2FD0, 0x2A80, 0x2530 };

constexpr uint16_t vzone_tbl[disk_types][16] = {
    { 0x0124, 0x0248, 0x035A, 0x047E, 0x05A2, 0x06B4, 0x07C6, 0x08D8, 0x09EA, 0x0AB6, 0x0B82, 0x0C94, 0x0DA6, 0x0EB8, 0x0FCA, 0x10DC },
    { 0x0124, 0x0248, 0x035A, 0x046C, 0x057E, 0x06A2, 0x07C6, 0x08D8, 0x09EA, 0x0AFC, 0x0BC8, 0x0C94, 0x0DA6, 0x0EB8, 0x0FCA, 0x10DC },
    { 0x0124, 0x0248, 0x035A, 0x046C, 0x057E, 0x0690, 0x07A2, 0x08C6, 0x09EA, 0x0AFC, 0x0C0E, 0x0CDA, 0x0DA6, 0x0EB8, 0x0FCA, 0x10DC },
    { 0x0124, 0x0248, 0x035A, 0x046C, 0x057E, 0x0690, 0x07A2, 0x08B4, 0x09C6, 0x0AEA, 0x0C0E, 0x0D20, 0x0DEC, 0x0EB8, 0x0FCA, 0x10DC },
    { 0x0124, 0x0248, 0x035A, 0x046C, 0x057E, 0x0690, 0x07A2, 0x08B4, 0x09C6, 0x0AD8, 0x0BEA, 0x0D0E, 0x0E32, 0x0EFE, 0x0FCA, 0x10DC },
    { 0x0124, 0x0248, 0x035A, 0x046C, 0x057E, 0x0690, 0x07A2, 0x086E, 0x0980, 0x0A92, 0x0BA4, 0x0CB6, 0x0DC8, 0x0EEC, 0x1010, 0x10DC },
    { 0x0124, 0x0248, 0x035A, 0x046C, 0x057E, 0x0690, 0x07A2, 0x086E, 0x093A, 0x0A4C, 0x0B5E, 0x0C70, 0x0D82, 0x0E94, 0x0FB8, 0x10DC },
};

constexpr uint8_t pzone_tbl[disk_types][16] = {
    { 0x00, 0x01, 0x02, 0x09, 0x08, 0x03, 0x04, 0x05, 0x06, 0x07, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A },
    { 0x00, 0x01, 0x02, 0x03, 0x0A, 0x09, 0x08, 0x04, 0x05, 0x06, 0x07, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x0B, 0x0A, 0x09, 0x08, 0x05, 0x06, 0x07, 0x0F, 0x0E, 0x0D, 0x0C },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x06, 0x07, 0x0F, 0x0E, 0x0D },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x07, 0x0F, 0x0E },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08, 0x0F },
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x0F, 0x0E, 0x0D, 0x0C, 0x0B, 0x0A, 0x09, 0x08 },
};

// LEORAM_START_LBA and LEORAM_BYTE.
constexpr uint16_t ram_start_tbl[disk_types] = { 0x05A2, 0x07C6, 0x09EA, 0x0C0E, 0x0E32, 0x1010, 0x10DC };
constexpr uint32_t ram_byte_tbl[disk_types] = { 0x024A9DC0, 0x01C226C0, 0x01450F00, 0x00D35680, 0x006CFD40, 0x001DA240, 0 };

// The system area: a retail disk's copies are LBAs 0, 1, 8 and 9 (leo_sys_form_lbas), each a block of 85
// identical 0xE8-byte sectors (leo_sys_form). Its country is JPN's or USA's.
constexpr uint32_t sys_area_lbas[] = { 0, 1, 8, 9 };
constexpr uint32_t country_jpn = 0xE848D316;
constexpr uint32_t country_usa = 0x2263EE56;

// Each LBA's offset, by type: lba_offsets[type][lba], with lba_offsets[type][lbas] the disk's size.
struct Offsets {
    uint32_t at[disk_types][lbas + 1];
    Offsets() {
        for (uint32_t t = 0; t < disk_types; t++) {
            at[t][0] = 0;
            for (uint32_t lba = 0; lba < lbas; lba++) {
                at[t][lba + 1] = at[t][lba] + block_size(t, lba);
            }
        }
    }
};

const Offsets& offsets() {
    static const Offsets o;
    return o;
}

uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// The file system's management area (mfs.h's MfsRamArea) and its backup: the writable area's first three LBAs and
// the next three. Its words exclusive-or to 0, by the checksum in its ID (mfs_ram.c's Mfs_CheckChecksum).
constexpr uint32_t volume_lbas = 3;
constexpr char volume_id[] = "64dd-Multi";
constexpr uint32_t volume_checksum = 0x2C;

// Sets the checksum right in a management area, if one is at p.
void repair_checksum(uint8_t* p, size_t size) {
    if (std::memcmp(p, volume_id, sizeof(volume_id) - 1) != 0) {
        return;
    }
    uint8_t sum[4] = {};
    for (size_t i = 0; i < size; i++) {
        sum[i % 4] ^= p[i];
    }
    for (size_t i = 0; i < 4; i++) {
        p[volume_checksum + i] ^= sum[i];
    }
}

} // namespace

uint32_t block_size(uint32_t type, uint32_t lba) {
    if (type >= disk_types || lba >= lbas) {
        return 0;
    }
    // leoLba_to_vzone, then lbatobyte.c's zone.
    uint32_t vzone = 0;
    while (lba >= vzone_tbl[type][vzone]) {
        vzone++;
    }
    uint32_t zone = pzone_tbl[type][vzone];
    if (zone >= 8) {
        zone -= 7;
    }
    return byte_tbl[zone];
}

uint32_t lba_offset(uint32_t type, uint32_t lba) {
    return offsets().at[type][std::min(lba, lbas)];
}

uint32_t ram_start_lba(uint32_t type) {
    return ram_start_tbl[type];
}

uint32_t ram_bytes(uint32_t type) {
    return ram_byte_tbl[type];
}

bool write_file_replacing(const std::filesystem::path& path, const std::vector<uint8_t>& data) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::filesystem::path temp = path;
    temp += ".temp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data.data()), data.size());
        if (!out.good()) {
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

std::unique_ptr<Disk> Disk::open(const std::filesystem::path& ndd, Options options, std::string* error) {
    auto fail = [error](std::string why) -> std::unique_ptr<Disk> {
        if (error != nullptr) {
            *error = std::move(why);
        }
        return nullptr;
    };

    std::error_code ec;
    uintmax_t size = std::filesystem::file_size(ndd, ec);
    if (ec || size != ndd_size) {
        return fail("the disk image isn't an .ndd (" + std::to_string(ndd_size) + " bytes)");
    }

    std::unique_ptr<Disk> disk{ new Disk() };
    disk->options_ = std::move(options);
    disk->file_.open(ndd, std::ios::binary);
    if (!disk->file_.good()) {
        return fail("the disk image can't be read");
    }

    // The system area lies in zone 0 for every type, so where it is doesn't depend on the type it says.
    bool found = false;
    std::vector<uint8_t> block;
    for (uint32_t lba : sys_area_lbas) {
        if (!disk->read_lbas(lba, 1, block)) {
            continue;
        }
        const uint8_t* sys = block.data();
        uint32_t country = be32(sys);
        uint8_t disk_type = sys[5];
        if ((country == country_jpn || country == country_usa) && sys[4] == 0x10 && (disk_type & 0xF0) == 0x10 &&
            (disk_type & 0x0F) < disk_types) {
            disk->type_ = disk_type & 0x0F;
            found = true;
            break;
        }
    }
    if (!found) {
        return fail("the disk image has no retail system area");
    }

    if (!disk->read_lbas(disk_id_lba, 1, block)) {
        return fail("the disk image can't be read");
    }
    std::copy_n(block.begin(), disk_id_size, disk->disk_id_.begin());

    // The writable area: the .ndd's, then the save file's.
    uint32_t start = ram_start_lba(disk->type_);
    uint32_t area = lba_offset(disk->type_, lbas) - lba_offset(disk->type_, start);
    disk->ram_.resize(area);
    if (area != 0) {
        std::lock_guard lock{ disk->file_mutex_ };
        disk->file_.seekg(lba_offset(disk->type_, start));
        disk->file_.read(reinterpret_cast<char*>(disk->ram_.data()), area);
        if (!disk->file_.good()) {
            return fail("the disk image can't be read");
        }
        uint32_t volume = lba_offset(disk->type_, start + volume_lbas) - lba_offset(disk->type_, start);
        uint32_t both = lba_offset(disk->type_, start + 2 * volume_lbas) - lba_offset(disk->type_, start);
        repair_checksum(disk->ram_.data(), volume);
        repair_checksum(disk->ram_.data() + volume, both - volume);
    }
    const std::filesystem::path& save = disk->options_.save_path;
    if (!save.empty() && std::filesystem::exists(save, ec)) {
        uintmax_t save_size = std::filesystem::file_size(save, ec);
        if (ec || save_size != area) {
            return fail("the disk's save file is " + std::to_string(save_size) + " bytes, not the writable area's " +
                        std::to_string(area));
        }
        std::ifstream in(save, std::ios::binary);
        in.read(reinterpret_cast<char*>(disk->ram_.data()), area);
        if (!in.good()) {
            return fail("the disk's save file can't be read");
        }
    }

    if (!save.empty()) {
        disk->saver_ = std::thread([d = disk.get()] { d->saver_main(); });
    }
    return disk;
}

Disk::~Disk() {
    if (saver_.joinable()) {
        {
            std::lock_guard lock{ saver_mutex_ };
            stopping_ = true;
        }
        saver_cv_.notify_all();
        saver_.join();
    }
    flush();
}

bool Disk::read_lbas(uint32_t lba, uint32_t n, std::vector<uint8_t>& out) {
    if (lba > lbas || n > lbas - lba) {
        return false;
    }
    uint32_t begin = lba_offset(type_, lba);
    uint32_t end = lba_offset(type_, lba + n);
    out.resize(end - begin);

    // Where the run meets the writable area: the bytes before come from the .ndd, the rest from memory.
    uint32_t ram_begin = ram_.empty() ? end : std::clamp(lba_offset(type_, ram_start_lba(type_)), begin, end);
    if (ram_begin > begin) {
        std::lock_guard lock{ file_mutex_ };
        file_.clear();
        file_.seekg(begin);
        file_.read(reinterpret_cast<char*>(out.data()), ram_begin - begin);
        if (!file_.good()) {
            return false;
        }
    }
    if (ram_begin < end) {
        std::lock_guard lock{ ram_mutex_ };
        uint32_t ram_offset = ram_begin - lba_offset(type_, ram_start_lba(type_));
        std::copy_n(ram_.begin() + ram_offset, end - ram_begin, out.begin() + (ram_begin - begin));
    }
    return true;
}

bool Disk::write_lbas(uint32_t lba, uint32_t n, const uint8_t* data, size_t size) {
    uint32_t start = ram_start_lba(type_);
    if (lba < start || lba > lbas || n > lbas - lba) {
        return false;
    }
    uint32_t begin = lba_offset(type_, lba);
    uint32_t end = lba_offset(type_, lba + n);
    if (size != end - begin) {
        return false;
    }
    {
        std::lock_guard lock{ ram_mutex_ };
        std::copy_n(data, size, ram_.begin() + (begin - lba_offset(type_, start)));
        auto now = std::chrono::steady_clock::now();
        if (!dirty_) {
            first_unsaved_ = now;
        }
        dirty_ = true;
        last_write_ = now;
    }
    saver_cv_.notify_all();
    return true;
}

bool Disk::flush() {
    std::vector<uint8_t> copy;
    {
        std::lock_guard lock{ ram_mutex_ };
        if (!dirty_ || options_.save_path.empty()) {
            return true;
        }
        copy = ram_;
        dirty_ = false;
    }
    if (!options_.save_writer(options_.save_path, copy)) {
        std::fprintf(stderr, "leo_dd: the disk's save file couldn't be written\n");
        std::lock_guard lock{ ram_mutex_ };
        dirty_ = true;
        return false;
    }
    return true;
}

// Waits for a write, then for the quiet after the last of a run (save_delay, at most save_delay_max from its
// first), and writes the save file.
void Disk::saver_main() {
    std::unique_lock lock{ saver_mutex_ };
    while (!stopping_) {
        std::chrono::steady_clock::time_point due;
        bool dirty;
        {
            std::lock_guard ram_lock{ ram_mutex_ };
            dirty = dirty_;
            due = std::min(last_write_ + options_.save_delay, first_unsaved_ + options_.save_delay_max);
        }
        if (!dirty) {
            saver_cv_.wait_for(lock, std::chrono::milliseconds(500));
            continue;
        }
        if (std::chrono::steady_clock::now() < due) {
            saver_cv_.wait_until(lock, due);
            continue;
        }
        lock.unlock();
        flush();
        lock.lock();
    }
}

int32_t Disk::leo_check_read(uint32_t lba, uint32_t n, uint32_t* bytes) const {
    *bytes = 0;
    if ((lba | n) & 0xFFFF0000) {
        return error_lba_out_of_range;
    }
    lba += sys_lbas;
    if (lba + n > lbas || (n == 0 && lba >= lbas)) {
        return error_lba_out_of_range;
    }
    *bytes = lba_offset(type_, lba + n) - lba_offset(type_, lba);
    return error_good;
}

int32_t Disk::leo_check_write(uint32_t lba, uint32_t n, uint32_t* bytes) const {
    *bytes = 0;
    if ((lba | n) & 0xFFFF0000) {
        return error_lba_out_of_range;
    }
    lba += sys_lbas;
    if (lba >= lbas || lba + n > lbas) {
        return error_lba_out_of_range;
    }
    if (lba < ram_start_lba(type_)) {
        return error_write_protect;
    }
    *bytes = lba_offset(type_, lba + n) - lba_offset(type_, lba);
    return error_good;
}

// lbatobyte.c: the bytes in n LBAs from start_lba; out of range once a further LBA would be past the disk.
int32_t Disk::leo_lba_to_byte(int32_t start_lba, uint32_t n, int32_t* bytes) const {
    uint32_t lba = uint32_t(start_lba) + sys_lbas;
    uint32_t total = 0;
    while (n > 0) {
        total += block_size(type_, lba);
        n--;
        lba++;
        if (n > 0 && lba >= lbas) {
            return error_lba_out_of_range;
        }
    }
    *bytes = int32_t(total);
    return error_good;
}

// bytetolba.c: how many LBAs from start_lba hold nbytes, the last one partly.
int32_t Disk::leo_byte_to_lba(int32_t start_lba, uint32_t nbytes, int32_t* n) const {
    uint32_t lba = uint32_t(start_lba) + sys_lbas;
    uint32_t count = 0;
    while (nbytes != 0) {
        uint32_t size = block_size(type_, lba);
        nbytes = nbytes < size ? 0 : nbytes - size;
        count++;
        lba++;
        if (nbytes != 0 && lba >= lbas) {
            return error_lba_out_of_range;
        }
    }
    *n = int32_t(count);
    return error_good;
}

} // namespace leo_dd
