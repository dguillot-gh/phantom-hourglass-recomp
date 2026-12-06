// Unit tests for ntr::game::registry() and multi-game ROM identification (no game data needed).
#include <cstdio>
#include <string>
#include <vector>

#include "ntr/game_registry.hpp"

static int failures = 0;
#define CHECK(cond)                                                                        \
    do {                                                                                   \
        if (!(cond)) {                                                                     \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);  \
            failures++;                                                                    \
        }                                                                                  \
    } while (0)

int main() {
    const auto reg = ntr::game::registry();
    CHECK(reg.size() == 2);

    const auto* ph = ntr::game::find_game("ph");
    const auto* st = ntr::game::find_game("st");
    CHECK(ph != nullptr);
    CHECK(st != nullptr);
    CHECK(ntr::game::find_game("unknown") == nullptr);

    if (ph) {
        CHECK(std::string(ph->short_name) == "PH");
        CHECK(std::string(ph->rom_filename) == "azee.nds");
        CHECK(std::string(ph->save_filename) == "azee.sav");
        CHECK(!ph->known_roms.empty());
        CHECK(ph->recompiler_config != nullptr);
        ntr::KnownRom azee{"", "", 0, "AZEE", "USA", "", true, 0};
        ntr::KnownRom azep{"", "", 0, "AZEP", "Europe", "", true, 0};
        CHECK(ph->recompiler_config(azee) == "azee");
        CHECK(ph->recompiler_config(azep) == "azep");
    }

    if (st) {
        CHECK(std::string(st->short_name) == "ST");
        CHECK(std::string(st->rom_filename) == "bkie.nds");
        CHECK(std::string(st->save_filename) == "bkie.sav");
        CHECK(!st->known_roms.empty());
        CHECK(st->recompiler_config != nullptr);
        ntr::KnownRom bkie{"", "", 0, "BKIE", "USA", "", true, 0};
        ntr::KnownRom bkip0{"", "", 0, "BKIP", "Europe", "", true, 0};
        ntr::KnownRom bkip1{"", "", 0, "BKIP", "Europe (Rev 1)", "", true, 1};
        CHECK(st->recompiler_config(bkie) == "bkie");
        CHECK(st->recompiler_config(bkip0) == "bkip");
        CHECK(st->recompiler_config(bkip1) == "bkip1");
    }

    // Unrecognized bytes should return {nullptr, nullptr}.
    const std::vector<uint8_t> bogus(128, 0x42);
    const auto [g, r] = ntr::game::identify_rom(bogus);
    CHECK(g == nullptr);
    CHECK(r == nullptr);

    if (failures == 0) std::printf("test_game_registry: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
