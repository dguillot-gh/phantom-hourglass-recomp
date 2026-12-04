// What the engine's frontend asks of the game (plan 3.4, ntr::game). Each game implements it in its own files
// (<game>_game.cpp, <game>_hooks.cpp); the engine's files call only this.
#pragma once

#include <string>

#include "ntr/rom.hpp"

namespace ntr::game {

// The recompiler config folder for this dump, under config/ (one per release: "azee", "azep"; "bkie", "bkip",
// "bkip1" for Spirit Tracks Europe Revision 1, whose overlays differ).
std::string recompiler_config(const KnownRom& rom);

// A hook of the game's hooks.txt by name, for the game module; null if there is none of that name.
void* find_hook(const char* name);

}  // namespace ntr::game
