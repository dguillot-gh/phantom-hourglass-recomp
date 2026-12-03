#include <array>
#include <cstdio>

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

// Phantom Hourglass (USA and Europe). Each region's clean and patched dumps share one config
// (frontend/config/azee for USA, frontend/config/azep for Europe, from zeldaret/ph): the patches change code
// inside the game's functions and append their own helpers without moving existing function starts.
static const KnownRom kKnownRoms[] = {
    {"4c8f52dd719918bbcd46e73a8bae8628139c1b85", "", 0, "AZEE", "USA",
     "The Legend of Zelda - Phantom Hourglass (USA) (En,Fr,Es)", true},
    {"7e0d26d143992f1eee182b24f1abb9e7f038eacf", "404e6312", 0, "AZEE", "USA (D-pad patch)",
     "The Legend of Zelda - Phantom Hourglass (USA) (D-pad patch)", true},
    {"2e61c66d449c64e4d79a4b8694712803f45878c1", "b47fcfc9", 0, "AZEE", "USA (D-pad patch PT-BR)",
     "The Legend of Zelda - Phantom Hourglass (USA) (D-pad patch PT-BR)", true},
    {"8915d99da2dd99bd2c05bc7a79fd2660a5e8ce5e", "5b02447a", 0, "AZEE", "USA (Button controls patch)",
     "The Legend of Zelda - Phantom Hourglass (USA) (Button controls patch)", true},
    {"02be55db55cf254bd064d2b3eb368b92a5b4156d", "", 0, "AZEP", "Europe",
     "The Legend of Zelda - Phantom Hourglass (Europe) (En,Fr,De,Es,It)", true},
    {"8e3bbda6056c47f06fecf1a06d9f144a19283d88", "fbb3c296", 0, "AZEP", "Europe (D-pad patch)",
     "The Legend of Zelda - Phantom Hourglass (Europe) (D-pad patch)", true},
};

std::span<const KnownRom> known_roms() { return kKnownRoms; }

const KnownRom* find_known_rom(const Sha1Digest& digest) {
    std::string hex = to_hex(digest);
    for (const KnownRom& r : kKnownRoms)
        if (hex == r.sha1_hex) return &r;
    return nullptr;
}

const KnownRom* find_known_rom(std::span<const uint8_t> rom) {
    if (const KnownRom* r = find_known_rom(sha1(rom))) return r;
    const std::string crc = crc32_hex(crc32(rom));
    for (const KnownRom& r : kKnownRoms)
        if (!*r.sha1_hex && crc == r.crc32_hex && rom.size() == r.size) return &r;
    return nullptr;
}

}  // namespace ntr
