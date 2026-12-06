// Spirit Tracks's side of ntr::game (game.hpp) that the game builder needs too (the Android shell's stbuild library).
#include <cctype>

#include "game.hpp"
#include "ntr/game_registry.hpp"

namespace ntr {
#ifdef NTR_SUITE_BUILD
std::span<const KnownRom> known_roms() { return st::known_roms(); }
#endif
namespace game {

// USA (bkie), Europe (bkip), Europe Revision 1 (bkip1: its overlays differ).
std::string recompiler_config(const KnownRom& rom) {
    std::string code = rom.game_code;
    for (char& c : code) c = char(std::tolower(static_cast<unsigned char>(c)));
    return rom.revision == 1 ? code + "1" : code;
}

// No achievements in Spirit Tracks yet: the menus say "Coming soon".
bool achievements(AchievementsSnapshot&) { return false; }
void reset_achievements() {}

}  // namespace game
}  // namespace ntr
