#include <array>
#include <cstdio>

#include "ntr/game_registry.hpp"
#include "ntr/rom.hpp"

namespace ntr {

uint32_t crc32(std::span<const uint8_t> data) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (uint8_t b : data) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return ~c;
}

std::string crc32_hex(uint32_t crc) {
    char buf[9];
    std::snprintf(buf, sizeof buf, "%08x", crc);
    return buf;
}

#ifdef NTR_SUITE_BUILD
const KnownRom* find_known_rom(const Sha1Digest& digest) {
    const std::string hex = to_hex(digest);
    for (const auto& g : game::registry())
        for (const KnownRom& r : g.known_roms)
            if (r.sha1_hex && hex == r.sha1_hex) return &r;
    return nullptr;
}

const KnownRom* find_known_rom(std::span<const uint8_t> rom) {
    return game::identify_rom(rom).second;
}
#else
// The lookups. The table is the game's: known_roms() is defined in game/known_roms.cpp.
const KnownRom* find_known_rom(const Sha1Digest& digest) {
    std::string hex = to_hex(digest);
    for (const KnownRom& r : known_roms())
        if (hex == r.sha1_hex) return &r;
    return nullptr;
}

const KnownRom* find_known_rom(std::span<const uint8_t> rom) {
    if (const KnownRom* r = find_known_rom(sha1(rom))) return r;
    const std::string crc = crc32_hex(crc32(rom));
    for (const KnownRom& r : known_roms())
        if (!*r.sha1_hex && crc == r.crc32_hex && rom.size() == r.size) return &r;
    return nullptr;
}
#endif

}  // namespace ntr
