#include "game_module.hpp"

#include <SDL3/SDL.h>

#include "ntr/recomp.h"
#include "game.hpp"
#include "game_info.hpp"

namespace ntr {

std::filesystem::path default_module_path() {
#ifdef __ANDROID__
    return "lib" NTR_GAME_SHORT "_game.so";  // (packaged in the APK: the dynamic linker finds it by name in the app's library folder)
#endif
    std::filesystem::path dir = SDL_GetBasePath() ? std::filesystem::path(SDL_GetBasePath()) : std::filesystem::path(".");
#if defined(_WIN32)
    return dir / (NTR_GAME_SHORT "_game.dll");
#elif defined(__APPLE__)
    return dir / ("lib" NTR_GAME_SHORT "_game.dylib");
#else
    return dir / ("lib" NTR_GAME_SHORT "_game.so");
#endif
}

bool load_game_module(const std::filesystem::path& path, ntr::GameCode& code, std::string& rom_sha1, std::string& error) {
    SDL_SharedObject* lib = SDL_LoadObject(path.string().c_str());
    if (!lib) {
        error = "cannot load the game module " + path.string() + ": " + SDL_GetError();
        return false;
    }
    auto load = reinterpret_cast<NtrGameLoadFn>(SDL_LoadFunction(lib, NTR_GAME_LOAD_SYMBOL));
    if (!load) {
        error = path.string() + " is not a game module (no " NTR_GAME_LOAD_SYMBOL ")";
        SDL_UnloadObject(lib);
        return false;
    }
    // The API table must outlive the module's use of it: the module keeps a copy, but keep ours for its life too.
    static NtrHostApi api;
    ntr_fill_host_api(&api);
    api.find_hook = &ntr::game::find_hook;
    const NtrGameInfo* info = load(&api);
    if (!info || info->abi != NTR_ABI_VERSION) {
        error = path.string() + " was built for another version of this program: rebuild it (python scripts/build.py build)";
        SDL_UnloadObject(lib);
        return false;
    }
    code.game_code = info->game_code ? info->game_code : "";
    rom_sha1 = info->rom_sha1 ? info->rom_sha1 : "";
    code.functions = info->functions;
    code.function_count = info->function_count;
    code.overlays = info->overlays;
    code.overlay_count = info->overlay_count;
    return true;  // (never unloaded: the game's code runs until exit)
}

}  // namespace ntr
