// Builds the game module from the player's ROM on their own device: the recompiler (ROM → C) then TinyCC (C → module).
// Used by the shell APK (android_build.cpp) and the PC program's first-run setup (main.cpp).
#pragma once

#include <atomic>
#include <string>

namespace ntr {

// `assets`: tcc/include (TinyCC's headers + stdint.h/string.h), tcc/lib (Windows: msvcrt.def, chkstk.S, dllstart.c),
// rt (runtime/include), config/<release> (the recompiler config per release: ntr::game::recompiler_config). `work` is scratch (~200 MB, removed after).
// Returns "" on success, else a message for the player. `progress` goes 0-100.
// `keep_c` (optional): where the generated C goes after the build instead of being deleted, for the optimised
// build with clang (Android: GameOptimizer.java, PC: pc_optimizer.cpp). `compile` false: only recompile to C and
// leave it in `keep_c`, for clang to compile (no TinyCC).
std::string build_game(const std::string& rom_path, const std::string& assets, const std::string& out_module,
                       const std::string& work, std::atomic<int>& progress, const std::string& keep_c = "", bool compile = true);

// Multi-game suite variant: resolves known ROMs, recompiler config (assets/config/<game_id>/<release>/),
// and error messages from ntr::game::find_game(game_id).
std::string build_game_for(const std::string& game_id, const std::string& rom_path, const std::string& assets,
                           const std::string& out_module, const std::string& work, std::atomic<int>& progress,
                           const std::string& keep_c = "", bool compile = true);

}  // namespace ntr
