// The 64DD Expansion Kit as a game of its own beside the USA one (src/game/expansion_kit.cpp): its entry for the
// runtime, its start, and the disk the player gives it. In a build with FZEROX_EXPANSION_KIT only (CMakeLists.txt).
#pragma once

#include <filesystem>
#include <span>
#include <string>

#include "librecomp/game.hpp"

namespace expansion_kit {

// The game's id: its stored ROM is <id>.z64 and its disk <id>.ndd in the config folder, its saves saves/<id>.bin (the
// cartridge's SRAM) and saves/<id>.disk.bin (the disk's writable area).
inline constexpr char8_t game_id[] = u8"fzerox.n64dd.us";
inline constexpr char mod_game_id[] = "fzerox-expansion-kit";
inline constexpr char display_name[] = "F-Zero X Expansion Kit";

// The runtime's entry for it, made from the USA game's: the same cartridge, another start.
recomp::GameEntry game_entry(const recomp::GameEntry& usa_game);

// Whether the file is the Expansion Kit's disk in English, with why not in error.
bool check_disk(const std::filesystem::path& ndd, std::string* error);
// Checks the player's disk and copies it into the config folder, as Load ROM does with a ROM.
bool store_disk(const std::filesystem::path& ndd, std::string* error);
// The disk to play from: use_disk's if it was given one, else the stored one.
void use_disk(const std::filesystem::path& ndd);
std::filesystem::path disk_path();

// Whatever a start needs: a good disk, and the USA ROM stored under the Kit's id too (copied from usa_game's stored
// one the first time). False, with what is missing in error.
bool prepare(const recomp::GameEntry& usa_game, std::string* error);

} // namespace expansion_kit
