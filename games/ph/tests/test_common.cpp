// Unit tests for ntr_common that need no game data.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ntr/rom.hpp"

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                   \
        }                                                                 \
    } while (0)

static std::string sha1_hex(const char* s) {
    return ntr::to_hex(ntr::sha1({reinterpret_cast<const uint8_t*>(s), std::strlen(s)}));
}

static void test_sha1() {
    CHECK(sha1_hex("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(sha1_hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(sha1_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
    std::string million(1000000, 'a');
    CHECK(sha1_hex(million.c_str()) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
}

static void test_crc32() {
    const auto crc = [](const char* s) {
        return ntr::crc32_hex(ntr::crc32({reinterpret_cast<const uint8_t*>(s), std::strlen(s)}));
    };
    CHECK(crc("") == "00000000");
    CHECK(crc("123456789") == "cbf43926");  // the standard check value
}

static void test_blz() {
    // Region = uncompressed prefix "XY" + compressed stream + footer. The stream is read backwards:
    // flag byte 0x08 = four literals (D, C, B, A) then one reference (len 18, disp 4).
    const uint8_t compressed[] = {
        'X', 'Y',                 // uncompressed prefix (left untouched)
        0x01, 0xF0,               // reference: v = 0xF001 -> len 15+3, disp 1+3
        'A', 'B', 'C', 'D',       // literals, consumed from the end
        0x08,                     // flags
        0xFF,                     // padding covered by the footer length
        0x10, 0x00, 0x00, 0x09,   // compressed length 0x10, footer length 9
        0x06, 0x00, 0x00, 0x00,   // output grows by 6 bytes
    };
    auto out = ntr::blz_decompress(compressed);
    CHECK(std::string(out.begin(), out.end()) == "XYCDABCDABCDABCDABCDABCD");
}

static ntr::Sha1Digest digest_of(const std::string& hex) {
    ntr::Sha1Digest d{};
    for (size_t i = 0; i < d.size(); i++) d[i] = uint8_t(std::stoul(hex.substr(i * 2, 2), nullptr, 16));
    return d;
}

static void test_known_roms() {
    const ntr::KnownRom* clean = ntr::find_known_rom(digest_of("4c8f52dd719918bbcd46e73a8bae8628139c1b85"));
    const ntr::KnownRom* ptbr = ntr::find_known_rom(digest_of("106ea240a9247d36dda67336439667898abbb98e"));
    CHECK(ptbr && std::string(ptbr->game_code) == "AZEE" && ptbr->supported);
    const ntr::KnownRom* dpad = ntr::find_known_rom(digest_of("7e0d26d143992f1eee182b24f1abb9e7f038eacf"));
    const ntr::KnownRom* dpad_ptbr = ntr::find_known_rom(digest_of("2e61c66d449c64e4d79a4b8694712803f45878c1"));
    CHECK(dpad_ptbr && std::string(dpad_ptbr->game_code) == "AZEE" && dpad_ptbr->supported);
    const ntr::KnownRom* patched = ntr::find_known_rom(digest_of("8915d99da2dd99bd2c05bc7a79fd2660a5e8ce5e"));
    const ntr::KnownRom* eur = ntr::find_known_rom(digest_of("02be55db55cf254bd064d2b3eb368b92a5b4156d"));
    const ntr::KnownRom* eur_dpad = ntr::find_known_rom(digest_of("8e3bbda6056c47f06fecf1a06d9f144a19283d88"));
    CHECK(clean && dpad && patched && eur && eur_dpad);
    if (clean && dpad && patched && eur && eur_dpad) {
        CHECK(std::string(clean->game_code) == "AZEE" && clean->supported);
        CHECK(std::string(dpad->game_code) == "AZEE" && dpad->supported);
        CHECK(std::string(dpad->crc32_hex) == "404e6312");
        CHECK(std::string(patched->game_code) == "AZEE" && patched->supported);
        CHECK(std::string(patched->crc32_hex) == "5b02447a");
        CHECK(std::string(eur->game_code) == "AZEP" && eur->supported);
        CHECK(std::string(eur_dpad->game_code) == "AZEP" && eur_dpad->supported);
        CHECK(std::string(eur_dpad->crc32_hex) == "fbb3c296");
    }
    CHECK(!ntr::find_known_rom(digest_of("0000000000000000000000000000000000000000")));
    // Every PH dump is listed by SHA-1 (none by CRC-32 and size alone), all revision 0.
    for (const ntr::KnownRom& r : ntr::known_roms()) CHECK(*r.sha1_hex && r.revision == 0);
    const std::vector<uint8_t> junk(64, 0);
    CHECK(!ntr::find_known_rom(std::span<const uint8_t>(junk)));
    // No dump is listed twice.
    for (const ntr::KnownRom& a : ntr::known_roms())
        for (const ntr::KnownRom& b : ntr::known_roms())
            if (&a != &b) CHECK(std::strcmp(a.game_code, b.game_code) != 0 || std::strcmp(a.sha1_hex, b.sha1_hex) != 0);
}

int main() {
    test_known_roms();
    test_sha1();
    test_crc32();
    test_blz();
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("all tests passed");
    return 0;
}
