#include "game_builder.hpp"
#ifndef NTR_SUITE_BUILD
#include "game.hpp"
#include "game_info.hpp"
#endif

#include <filesystem>
#include <fstream>
#include <vector>

#include "libtcc.h"
#include "ntr/game_registry.hpp"
#include "ntr/rom.hpp"
#include "recomp/recomp.hpp"

namespace fs = std::filesystem;

namespace ntr {
namespace {

std::string g_tcc_error;

void on_tcc_error(void*, const char* msg) {
    if (g_tcc_error.size() < 2000) g_tcc_error += std::string(msg) + "\n";
}

TCCState* new_tcc(const std::string& tcc_dir, int type) {
    TCCState* s = tcc_new();
    if (!s) return nullptr;
    tcc_set_error_func(s, nullptr, on_tcc_error);
    tcc_set_lib_path(s, tcc_dir.c_str());
    tcc_set_options(s, "-nostdlib -w");
    tcc_set_output_type(s, type);
    return s;
}

std::string u8(const fs::path& p) {
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

}  // namespace

std::string build_game_impl(const std::string& game_id, const std::string& rom_path, const std::string& assets,
                            const std::string& out_module, const std::string& work, std::atomic<int>& progress,
                            const std::string& keep_c, bool compile) {
    progress = 0;
    std::error_code ec;
    const fs::path gen = fs::u8path(work) / "gen", obj = fs::u8path(work) / "obj";
    fs::remove_all(fs::u8path(work), ec);
    fs::create_directories(gen, ec);
    fs::create_directories(obj, ec);

    // ---- 1. recompile (ntr-recomp's steps) ----
    try {
        ntr::Rom rom = ntr::Rom::open(rom_path);
        const ntr::KnownRom* known = nullptr;
        std::string config;
        if (!game_id.empty()) {
            const ntr::GameDescriptor* desc = ntr::game::find_game(game_id);
            if (!desc) return "Unknown game: " + game_id + ".";
            known = ntr::game::find_known_rom_in(desc->known_roms, rom.bytes());
            if (!known || !known->supported) return std::string("This ROM is not a supported ") + desc->title + " dump.";
            const std::string cfg_code = desc->recompiler_config(*known);
            config = assets + "/config/" + game_id + "/" + cfg_code;
            if (!fs::is_directory(fs::u8path(config), ec)) config = assets + "/config/" + cfg_code;
        } else {
#ifndef NTR_SUITE_BUILD
            known = ntr::find_known_rom(rom.bytes());  // (a patched dump without its SHA-1 listed: by CRC-32 and size)
            if (!known || !known->supported) return "This ROM is not a supported " NTR_GAME_TITLE " dump.";
            config = assets + "/config/" + ntr::game::recompiler_config(*known);
#else
            return "No game id specified.";
#endif
        }
        recomp::Program program = recomp::load_program(rom);
        program.rom_sha1 = ntr::to_hex(rom.sha1());
        // One recompiler config per release (config/<azee|azep>, config/<bkie|bkip|bkip1>): the game picks it.
        if (!fs::is_directory(fs::u8path(config), ec)) return "No recompiler config for " + std::string(known->game_code) + ".";
        recomp::load_regions(program, config);
        program.config = recomp::load_config(program, config);
        recomp::Analysis analysis = recomp::analyze(program);
        // The hot functions (config/hot.txt, C names, one per line: from a profile of the game) in files of their own,
        // for the optimised rebuild of just them (GameOptimizer.java / pc_optimizer.cpp).
        recomp::EmitOptions options;
        if (std::ifstream hot(fs::u8path(config) / "hot.txt"); hot)
            for (std::string line; std::getline(hot, line);) {
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                if (!line.empty() && line[0] != '#') options.hot.insert(line);
            }
        recomp::emit_c(program, analysis, u8(gen), options);
    } catch (const std::exception& e) {
        return std::string("Recompiling failed: ") + e.what();
    }
    progress = 20;
    if (!compile) {  // (clang compiles it: hand the C over)
        const fs::path keep = fs::u8path(keep_c);
        fs::remove_all(keep, ec);
        fs::create_directories(keep.parent_path(), ec);
        fs::rename(gen, keep, ec);
        if (ec) return "Cannot keep the C for the compiler: " + ec.message();
        fs::remove_all(fs::u8path(work), ec);
        progress = 100;
        return "";
    }

    // ---- 2. compile each C file to an object (one TinyCC state each), then link the module ----
    std::vector<fs::path> sources;
    for (const auto& e : fs::directory_iterator(gen, ec))
        if (e.path().extension() == ".c") sources.push_back(e.path());
    if (sources.empty()) return "Recompiling wrote no C files.";
    const std::string tcc_dir = assets + "/tcc";
#ifdef _WIN32
    // No CRT: the DLL's entry point and __chkstk (TinyCC calls it for big stack frames) are compiled with the game.
    sources.push_back(fs::u8path(tcc_dir) / "lib" / "dllstart.c");
    sources.push_back(fs::u8path(tcc_dir) / "lib" / "chkstk.S");
#endif
    std::vector<std::string> objects;
    for (size_t i = 0; i < sources.size(); i++) {
        g_tcc_error.clear();
        TCCState* s = new_tcc(tcc_dir, TCC_OUTPUT_OBJ);
        if (!s) return "Out of memory starting the compiler.";
        tcc_add_include_path(s, u8(gen).c_str());
        tcc_add_include_path(s, (assets + "/rt").c_str());
        tcc_add_include_path(s, (tcc_dir + "/include").c_str());
        tcc_define_symbol(s, "NTR_GAME_MODULE", "1");
        tcc_define_symbol(s, "__builtin_memcpy", "memcpy");  // (TinyCC's PE target leaves the builtin unresolved)
        const std::string o = u8(obj / sources[i].stem()) + ".o";
        const bool ok = tcc_add_file(s, u8(sources[i]).c_str()) == 0 && tcc_output_file(s, o.c_str()) == 0;
        tcc_delete(s);
        if (!ok) return "Compiling " + u8(sources[i].filename()) + " failed:\n" + g_tcc_error;
        objects.push_back(o);
        progress = 20 + int(75 * (i + 1) / sources.size());
    }
    g_tcc_error.clear();
    TCCState* s = new_tcc(tcc_dir, TCC_OUTPUT_DLL);
    if (!s) return "Out of memory starting the linker.";
    bool ok = true;
    for (const auto& o : objects) ok = ok && tcc_add_file(s, o.c_str()) == 0;
#ifdef _WIN32
    tcc_add_library_path(s, (tcc_dir + "/lib").c_str());
    ok = ok && tcc_add_library(s, "msvcrt") == 0;  // memcpy and friends
#elif defined(__ANDROID__)
    ok = ok && tcc_add_file(s, "/system/lib64/libc.so") == 0;  // memcpy and friends
#else
    // Desktop Linux: memcpy and friends from the system's C library (its path differs between distros).
    for (const char* libc : {"/lib/x86_64-linux-gnu/libc.so.6", "/usr/lib/x86_64-linux-gnu/libc.so.6", "/usr/lib64/libc.so.6",
                             "/lib64/libc.so.6", "/usr/lib/libc.so.6"})
        if (fs::exists(libc, ec)) {
            ok = ok && tcc_add_file(s, libc) == 0;
            break;
        }
#endif
    const std::string tmp = out_module + ".tmp";
    fs::create_directories(fs::u8path(out_module).parent_path(), ec);
    ok = ok && tcc_output_file(s, tmp.c_str()) == 0;
    tcc_delete(s);
    if (!ok) return "Linking the game failed:\n" + g_tcc_error;
    fs::remove(fs::u8path(out_module), ec);
    fs::rename(fs::u8path(tmp), fs::u8path(out_module), ec);
    if (ec) return "Cannot store the game: " + ec.message();
    if (!keep_c.empty()) {  // (the C for the optimised rebuild, and TinyCC's objects beside it: <keep_c>/../tcc-obj)
        const fs::path keep = fs::u8path(keep_c);
        fs::remove_all(keep, ec);
        fs::remove_all(keep.parent_path() / "tcc-obj", ec);
        fs::create_directories(keep.parent_path(), ec);
        fs::rename(gen, keep, ec);
        fs::rename(obj, keep.parent_path() / "tcc-obj", ec);
    }
    fs::remove_all(fs::u8path(work), ec);
    progress = 100;
    return "";
}

std::string build_game(const std::string& rom_path, const std::string& assets, const std::string& out_module,
                       const std::string& work, std::atomic<int>& progress, const std::string& keep_c, bool compile) {
    return build_game_impl("", rom_path, assets, out_module, work, progress, keep_c, compile);
}

std::string build_game_for(const std::string& game_id, const std::string& rom_path, const std::string& assets,
                           const std::string& out_module, const std::string& work, std::atomic<int>& progress,
                           const std::string& keep_c, bool compile) {
    return build_game_impl(game_id, rom_path, assets, out_module, work, progress, keep_c, compile);
}

}  // namespace ntr
