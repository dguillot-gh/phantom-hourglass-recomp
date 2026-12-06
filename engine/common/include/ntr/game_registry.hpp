// Game registry for Phantom Tracks: registers 1 game in standalone builds or multiple games (PH, ST) in the
// universal suite, enabling game-neutral ROM identification, config selection, and data directory isolation.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "ntr/rom.hpp"

namespace ntr {

struct GameDescriptor {
    const char* id = "";                // "ph", "st"
    const char* short_name = "";        // "PH", "ST"
    const char* title = "";             // "Phantom Hourglass", "Spirit Tracks"
    const char* series = "";            // "The Legend of Zelda"
    uint32_t accent_rgb = 0xF5A524;     // UI accent color
    int art_id = 0;                     // 0 = sea, 1 = railway
    const char* rom_filename = "";      // "azee.nds", "bkie.nds"
    const char* save_filename = "";     // "azee.sav", "bkie.sav"
    const char* module_stem = "";       // "ph_game", "st_game"
    const char* runtime_exe = "";       // "PhantomHourglass", "SpiritTracks"
    const char* legacy_pc_vendor = "";  // "PH-Recomp", "ST-Recomp"
    const char* legacy_pc_folder = "";  // "PhantomHourglass", "SpiritTracks"
    std::span<const KnownRom> known_roms{};
    std::string (*recompiler_config)(const KnownRom& rom) = nullptr;
};

namespace ph {
std::span<const KnownRom> known_roms();
std::string recompiler_config(const KnownRom& rom);
}  // namespace ph

namespace st {
std::span<const KnownRom> known_roms();
std::string recompiler_config(const KnownRom& rom);
}  // namespace st

namespace game {

// Registered games in this build (1 for standalone PH/ST, 2 for the Phantom Tracks suite).
std::span<const GameDescriptor> registry();

// Overrides the registered games list (primarily for unit tests or custom host registration).
void set_registry(std::span<const GameDescriptor> games);

// Finds a registered game by its id ("ph", "st"). Returns nullptr if not registered.
const GameDescriptor* find_game(std::string_view id);

// Looks up a ROM in a specific KnownRom table by SHA-1, or by CRC-32 + size for entries without SHA-1.
const KnownRom* find_known_rom_in(std::span<const KnownRom> table, std::span<const uint8_t> rom);

// Identifies a ROM image across all registered games. Returns {nullptr, nullptr} if unrecognized.
std::pair<const GameDescriptor*, const KnownRom*> identify_rom(std::span<const uint8_t> rom);

}  // namespace game

}  // namespace ntr
