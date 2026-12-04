// Phantom Hourglass's side of ntr::game (game.hpp) that the game builder needs too (the Android shell's phbuild library).
#include <cctype>

#include "game.hpp"

namespace ntr::game {

// USA (azee) or Europe (azep).
std::string recompiler_config(const KnownRom& rom) {
    std::string code = rom.game_code;
    for (char& c : code) c = char(std::tolower(static_cast<unsigned char>(c)));
    return code;
}

}  // namespace ntr::game
