#include "ntr/game_registry.hpp"

#include <cctype>
#include <vector>

namespace ntr {

namespace ph {
std::string recompiler_config(const KnownRom& rom) {
    std::string code = rom.game_code ? rom.game_code : "";
    for (char& c : code) c = char(std::tolower(static_cast<unsigned char>(c)));
    return code;
}
}  // namespace ph

namespace st {
std::string recompiler_config(const KnownRom& rom) {
    std::string code = rom.game_code ? rom.game_code : "";
    for (char& c : code) c = char(std::tolower(static_cast<unsigned char>(c)));
    return rom.revision == 1 ? code + "1" : code;
}
}  // namespace st

namespace game {
namespace {

std::span<const GameDescriptor> g_custom_registry{};

#ifdef NTR_SUITE_BUILD
const GameDescriptor kSuiteGames[] = {
    {
        "ph",
        "PH",
        "Phantom Hourglass",
        "The Legend of Zelda",
        0xF5A524,
        0,
        "azee.nds",
        "azee.sav",
        "ph_game",
        "PhantomHourglass",
        "PH-Recomp",
        "PhantomHourglass",
        ph::known_roms(),
        &ph::recompiler_config,
    },
    {
        "st",
        "ST",
        "Spirit Tracks",
        "The Legend of Zelda",
        0x38BDF8,
        1,
        "bkie.nds",
        "bkie.sav",
        "st_game",
        "SpiritTracks",
        "ST-Recomp",
        "SpiritTracks",
        st::known_roms(),
        &st::recompiler_config,
    },
};
#endif

}  // namespace

std::span<const GameDescriptor> registry() {
    if (!g_custom_registry.empty()) return g_custom_registry;
#ifdef NTR_SUITE_BUILD
    return kSuiteGames;
#else
    return {};
#endif
}

void set_registry(std::span<const GameDescriptor> games) { g_custom_registry = games; }

const GameDescriptor* find_game(std::string_view id) {
    for (const auto& g : registry()) {
        if (g.id && id == g.id) return &g;
    }
    return nullptr;
}

const KnownRom* find_known_rom_in(std::span<const KnownRom> table, std::span<const uint8_t> rom) {
    const std::string hex = to_hex(sha1(rom));
    for (const KnownRom& r : table) {
        if (r.sha1_hex && hex == r.sha1_hex) return &r;
    }
    const std::string crc = crc32_hex(crc32(rom));
    for (const KnownRom& r : table) {
        if ((!r.sha1_hex || !*r.sha1_hex) && r.crc32_hex && crc == r.crc32_hex && rom.size() == r.size) return &r;
    }
    return nullptr;
}

std::pair<const GameDescriptor*, const KnownRom*> identify_rom(std::span<const uint8_t> rom) {
    const std::string hex = to_hex(sha1(rom));
    for (const auto& g : registry()) {
        for (const KnownRom& r : g.known_roms) {
            if (r.sha1_hex && hex == r.sha1_hex) return {&g, &r};
        }
    }
    const std::string crc = crc32_hex(crc32(rom));
    for (const auto& g : registry()) {
        for (const KnownRom& r : g.known_roms) {
            if ((!r.sha1_hex || !*r.sha1_hex) && r.crc32_hex && crc == r.crc32_hex && rom.size() == r.size) {
                return {&g, &r};
            }
        }
    }
    return {nullptr, nullptr};
}

}  // namespace game
}  // namespace ntr
