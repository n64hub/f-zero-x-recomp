// The Expansion Kit's 64DD drive, answered natively (src/game/leo_dd.cpp): the disk the Kit's start inserts,
// and what it puts in RDRAM for the Kit to find it there.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "leo_dd_disk.h"

namespace leo_dd {

// saves/<game id>.disk.bin under the config folder: the disk's writable area, beside the game's SRAM save
// (saves/<game id>.bin).
std::filesystem::path save_path(const std::u8string& game_id);

// Opens the player's .ndd, read only, with its writable area's save file for the game id, and makes it the
// disk in the drive. False, with why in error, when it isn't a retail disk's .ndd or the save file doesn't
// fit it; the drive is then empty.
bool insert(const std::filesystem::path& ndd, const std::u8string& game_id, std::string* error);
// Writes what is unsaved and empties the drive.
void eject();
// The disk in the drive, or nullptr; valid until the next insert or eject.
Disk* disk();

// Writes the disk's ID to leoBootID (0x800001A0), as the cartridge's boot does before LeoBootGame: the Kit
// reads only from a disk whose ID is that one (sys_leo_dd.c's SLLeoReadWrite).
void set_boot_id(uint8_t* rdram);

} // namespace leo_dd
