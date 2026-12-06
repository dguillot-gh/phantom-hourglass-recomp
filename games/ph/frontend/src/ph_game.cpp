// Phantom Hourglass's side of ntr::game (game.hpp) that the game builder needs too (the Android shell's phbuild library).
#include <cctype>

#include "game.hpp"
#include "ntr/game_registry.hpp"

namespace ntr {
#ifdef NTR_SUITE_BUILD
std::span<const KnownRom> known_roms() { return ph::known_roms(); }
#endif
namespace game {

// USA (azee) or Europe (azep).
std::string recompiler_config(const KnownRom& rom) {
    std::string code = rom.game_code;
    for (char& c : code) c = char(std::tolower(static_cast<unsigned char>(c)));
    return code;
}

}  // namespace game
}  // namespace ntr
