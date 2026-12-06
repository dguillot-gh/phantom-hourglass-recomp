// Phantom Tracks Universal PC Launcher (Phase 2L, L2 + PC L5).
// Models the SafeHouse launcher UX: one app for Phantom Hourglass and Spirit Tracks, each optional,
// with per-game data folders (games/<id>/), shared defaults (shared.ini), one-time legacy import,
// and isolated per-game runtime processes.
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "embedded_toolchain.hpp"
#include "game_builder.hpp"
#include "ntr/game_registry.hpp"
#include "ntr/rom.hpp"
#include "pc_launcher.hpp"
#ifdef NTR_PC_CLANG
#include "pc_optimizer.hpp"
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace suite {
extern const unsigned char kHdFontData[];
extern const size_t kHdFontSize;
}  // namespace suite

namespace fs = std::filesystem;

#ifdef _WIN32
namespace ntr {
std::string win_pick_rom(std::string& error);
std::string win_exe_path();
}  // namespace ntr
#endif

#ifndef NTR_BUILD_LABEL
#define NTR_BUILD_LABEL "dev"
#endif

namespace {

std::string u8(const fs::path& p) {
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

fs::path suite_default_data_root() {
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata)
        return fs::u8path(appdata) / "PhantomTracks";
    return fs::current_path() / "PhantomTracksData";
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home && *home)
        return fs::u8path(home) / "Library" / "Application Support" / "PhantomTracks";
    return fs::current_path() / "PhantomTracksData";
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg)
        return fs::u8path(xdg) / "PhantomTracks";
    if (const char* home = std::getenv("HOME"); home && *home)
        return fs::u8path(home) / ".local" / "share" / "PhantomTracks";
    return fs::current_path() / "PhantomTracksData";
#endif
}

fs::path legacy_pc_data_dir(const ntr::GameDescriptor& g) {
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata)
        return fs::u8path(appdata) / g.legacy_pc_vendor / g.legacy_pc_folder;
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home && *home)
        return fs::u8path(home) / "Library" / "Application Support" / g.legacy_pc_vendor / g.legacy_pc_folder;
#else
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg && *xdg)
        return fs::u8path(xdg) / g.legacy_pc_vendor / g.legacy_pc_folder;
    if (const char* home = std::getenv("HOME"); home && *home)
        return fs::u8path(home) / ".local" / "share" / g.legacy_pc_vendor / g.legacy_pc_folder;
#endif
    return {};
}

std::string module_filename(const ntr::GameDescriptor& g) {
#ifdef _WIN32
    return std::string(g.module_stem) + ".dll";
#elif defined(__APPLE__)
    return std::string("lib") + g.module_stem + ".dylib";
#else
    return std::string("lib") + g.module_stem + ".so";
#endif
}

std::string exe_filename(const char* stem) {
#ifdef _WIN32
    return std::string(stem) + ".exe";
#else
    return std::string(stem);
#endif
}

fs::path current_exe_dir() {
#ifdef _WIN32
    const std::string p = ntr::win_exe_path();
    if (!p.empty()) return fs::u8path(p).parent_path();
#elif defined(__linux__)
    std::error_code ec;
    const fs::path p = fs::read_symlink("/proc/self/exe", ec);
    if (!ec && !p.empty()) return p.parent_path();
#endif
    return fs::current_path();
}

std::string current_exe_sha1() {
    std::error_code ec;
    fs::path exe;
#ifdef _WIN32
    const std::string p = ntr::win_exe_path();
    if (!p.empty()) exe = fs::u8path(p);
#elif defined(__linux__)
    exe = fs::read_symlink("/proc/self/exe", ec);
#endif
    if (exe.empty() || !fs::is_regular_file(exe, ec)) return "";
    std::ifstream f(exe, std::ios::binary);
    if (!f) return "";
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return ntr::to_hex(ntr::sha1(buf));
}

std::vector<uint8_t> read_bytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

fs::path kept_rom(const fs::path& game_dir, const ntr::GameDescriptor& g) {
    std::error_code ec;
    const fs::path rom_dir = game_dir / "rom";
    if (!fs::is_directory(rom_dir, ec)) return {};
    const fs::path primary = rom_dir / g.rom_filename;
    if (fs::is_regular_file(primary, ec)) return primary;
    for (const auto& e : fs::directory_iterator(rom_dir, ec)) {
        if (e.is_regular_file(ec) && e.path().extension() == ".nds") return e.path();
    }
    return {};
}

std::string format_mtime(const fs::path& p) {
    std::error_code ec;
    const auto ft = fs::last_write_time(p, ec);
    if (ec) return "";
    const auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        ft - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    const std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm);
    return buf;
}

std::map<std::string, std::string> load_ini(const fs::path& p) {
    std::map<std::string, std::string> m;
    std::ifstream f(p);
    for (std::string line; std::getline(f, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        m[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return m;
}

void save_ini(const fs::path& p, const std::map<std::string, std::string>& m) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p);
    for (const auto& [k, v] : m) f << k << '=' << v << '\n';
}

std::string pick_rom_dialog(std::string& error) {
#ifdef _WIN32
    return ntr::win_pick_rom(error);
#else
    FILE* pipe = popen("zenity --file-selection --title=\"Select Nintendo DS ROM\" --file-filter=\"NDS ROMs (*.nds) | *.nds\" 2>/dev/null", "r");
    if (!pipe) {
        error = "No file picker available (install zenity or drag and drop the .nds file onto the window).";
        return "";
    }
    char buf[4096] = {};
    std::string out;
    if (fgets(buf, sizeof(buf), pipe)) out = buf;
    pclose(pipe);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
#endif
}

void open_folder_in_os(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", dir.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    std::string cmd = "open \"" + u8(dir) + "\" &";
    std::system(cmd.c_str());
#else
    std::string cmd = "xdg-open \"" + u8(dir) + "\" >/dev/null 2>&1 &";
    std::system(cmd.c_str());
#endif
}

bool build_game_with_progress(const ntr::GameDescriptor& g, const fs::path& game_dir, const fs::path& rom_path,
                              const fs::path& mod_path, const std::string& exe_id) {
    std::error_code ec;
    const fs::path assets_dir = game_dir / "toolchain_tmp";
    const fs::path work_dir = game_dir / "build_work";
    const std::string unpack_err = ntr::unpack_toolchain(u8(assets_dir));
    if (!unpack_err.empty()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Build failed", unpack_err.c_str(), nullptr);
        return false;
    }

    std::atomic<int> progress{0};
    std::atomic<bool> done{false};
    std::string build_err;

    std::thread worker([&]() {
#ifdef NTR_PC_CLANG
        if (ntr::pc_opt_available()) {
            const fs::path opt = ntr::pc_opt_dir(game_dir);
            const fs::path gen = opt / "gen";
            build_err = ntr::build_game_for(g.id, u8(rom_path), u8(assets_dir), u8(mod_path), u8(work_dir), progress,
                                            u8(gen), false);
            if (build_err.empty()) {
                fs::create_directories(opt, ec);
                fs::rename(assets_dir / "tcc" / "include", opt / "inc", ec);
                fs::rename(assets_dir / "rt", opt / "rt", ec);
                build_err = ntr::pc_clang_build(game_dir, mod_path, progress);
                if (!build_err.empty()) {
                    // Fall back to TinyCC if clang fails.
                    build_err = ntr::build_game_for(g.id, u8(rom_path), u8(assets_dir), u8(mod_path), u8(work_dir),
                                                    progress, "", true);
                }
            }
        } else
#endif
        {
            build_err = ntr::build_game_for(g.id, u8(rom_path), u8(assets_dir), u8(mod_path), u8(work_dir), progress,
                                            "", true);
        }
        done = true;
    });

    SDL_Window* win = SDL_CreateWindow(("Building " + std::string(g.title)).c_str(), 440, 140, 0);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, nullptr) : nullptr;
    while (!done) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {}
        if (ren) {
            SDL_SetRenderDrawColor(ren, 17, 24, 39, 255);
            SDL_RenderClear(ren);
            const SDL_FRect track{32, 62, 376, 16};
            SDL_SetRenderDrawColor(ren, 31, 41, 55, 255);
            SDL_RenderFillRect(ren, &track);
            const int p = std::clamp(progress.load(), 0, 100);
            const SDL_FRect bar{32, 62, 376.0f * float(p) / 100.0f, 16};
            SDL_SetRenderDrawColor(ren, Uint8(g.accent_rgb >> 16), Uint8(g.accent_rgb >> 8), Uint8(g.accent_rgb), 255);
            SDL_RenderFillRect(ren, &bar);
            SDL_RenderPresent(ren);
        }
        SDL_Delay(16);
    }
    worker.join();
    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    fs::remove_all(assets_dir, ec);
    fs::remove_all(work_dir, ec);

    if (!build_err.empty()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Build failed", build_err.c_str(), nullptr);
        return false;
    }
    if (!exe_id.empty()) {
        const fs::path id_path = game_dir / "game" / (std::string(g.module_stem) + ".id");
        fs::create_directories(id_path.parent_path(), ec);
        std::ofstream(id_path) << exe_id << '\n';
    }
    return true;
}

fs::path find_runtime_exe(const ntr::GameDescriptor& g) {
    const fs::path dir = current_exe_dir();
    const std::string name = exe_filename(g.runtime_exe);
    std::error_code ec;
    if (fs::is_regular_file(dir / name, ec)) return dir / name;
    const fs::path dev = dir.parent_path() / (std::string("runtime-") + g.id) / name;
    if (fs::is_regular_file(dev, ec)) return dev;
    const fs::path dev_rel = dir.parent_path().parent_path() / (std::string("runtime-") + g.id) / name;
    if (fs::is_regular_file(dev_rel, ec)) return dev_rel;
    return {};
}

int spawn_and_wait(const fs::path& exe, const std::vector<std::string>& args) {
#ifdef _WIN32
    std::wstring cmd = L"\"" + exe.wstring() + L"\"";
    for (const std::string& a : args) {
        const int n = MultiByteToWideChar(CP_UTF8, 0, a.c_str(), -1, nullptr, 0);
        std::wstring wa(n > 0 ? n - 1 : 0, L'\0');
        if (n > 1) MultiByteToWideChar(CP_UTF8, 0, a.c_str(), -1, wa.data(), n);
        cmd += L" \"" + wa + L"\"";
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.wstring().c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return int(code);
#else
    const pid_t pid = fork();
    if (pid == 0) {
        std::vector<char*> argv;
        std::string exe_s = u8(exe);
        argv.push_back(exe_s.data());
        std::vector<std::string> copy = args;
        for (auto& s : copy) argv.push_back(s.data());
        argv.push_back(nullptr);
        execvp(exe_s.c_str(), argv.data());
        _exit(127);
    }
    if (pid < 0) return -1;
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

bool copy_legacy_install(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (!fs::is_directory(src, ec)) return false;
    fs::create_directories(dst, ec);
    for (const char* sub : {"rom", "saves", "states"}) {
        if (fs::is_directory(src / sub, ec)) {
            fs::create_directories(dst / sub, ec);
            fs::copy(src / sub, dst / sub, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
        }
    }
    if (fs::is_regular_file(src / "settings.ini", ec) && !fs::exists(dst / "settings.ini", ec)) {
        fs::copy_file(src / "settings.ini", dst / "settings.ini", fs::copy_options::skip_existing, ec);
    }
    std::ofstream(dst / "imported.marker") << "1\n";
    return true;
}

std::vector<ntr::launcher::Option> build_options(const std::map<std::string, std::string>& cfg) {
    auto get = [&](const char* k, const char* def) {
        auto it = cfg.find(k);
        return it != cfg.end() ? it->second : std::string(def);
    };
    const std::string ren = get("renderer", "compute");
    const std::string scale = get("scale", "2");
    const std::string wide = get("wide_mode", "off");
    const std::string tex = get("textures", "pixels");
    const std::string hd = get("hd_text", "off");
    const std::string interp = get("interpolate", "off");
    return {
        {"Renderer", {"Software", "OpenGL", "Compute"}, ren == "software" ? 0 : ren == "opengl" ? 1 : 2, {true, true, true}},
        {"Scale", {"1x", "2x", "3x", "4x"}, scale == "1" ? 0 : scale == "3" ? 2 : scale == "4" ? 3 : 1, {true, true, true, true}},
        {"Widescreen", {"Off", "16:9", "21:9", "16:10"}, wide == "16:9" ? 1 : wide == "21:9" ? 2 : wide == "16:10" ? 3 : 0, {true, true, true, true}},
        {"Textures", {"Pixels", "Smooth", "Sharp", "xBR"}, tex == "smooth" ? 1 : tex == "sharp" ? 2 : tex == "xbr" ? 3 : 0, {true, true, true, true}},
        {"HD text", {"Off", "On"}, hd == "on" || hd == "1" ? 1 : 0, {true, true}},
        {"60 fps (smooth 3D)", {"Off", "On"}, interp == "on" || interp == "1" ? 1 : 0, {true, true}},
    };
}

void apply_option_change(std::map<std::string, std::string>& cfg, int idx, int choice) {
    if (idx == 0) cfg["renderer"] = choice == 0 ? "software" : choice == 1 ? "opengl" : "compute";
    else if (idx == 1) cfg["scale"] = std::to_string(choice + 1);
    else if (idx == 2) cfg["wide_mode"] = choice == 1 ? "16:9" : choice == 2 ? "21:9" : choice == 3 ? "16:10" : "off";
    else if (idx == 3) cfg["textures"] = choice == 1 ? "smooth" : choice == 2 ? "sharp" : choice == 3 ? "xbr" : "pixels";
    else if (idx == 4) cfg["hd_text"] = choice == 1 ? "on" : "off";
    else if (idx == 5) cfg["interpolate"] = choice == 1 ? "on" : "off";
}

}  // namespace

int main(int argc, char* argv[]) {
    fs::path data_root = suite_default_data_root();
    std::string cli_game;
    bool cli_continue = false;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data-dir" && i + 1 < argc) data_root = fs::u8path(argv[++i]);
        else if (a == "--game" && i + 1 < argc) cli_game = argv[++i];
        else if (a == "--continue") cli_continue = true;
    }

    const auto games = ntr::game::registry();
    if (games.empty()) return 1;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) return 1;

    const std::string exe_id = current_exe_sha1();
    int selected = 0;
    if (!cli_game.empty()) {
        for (size_t i = 0; i < games.size(); i++)
            if (cli_game == games[i].id) selected = int(i);
    }

    // Direct CLI launch (--game <id> --continue)
    if (!cli_game.empty() && cli_continue) {
        const auto& g = games[size_t(selected)];
        const fs::path gdir = data_root / "games" / g.id;
        const fs::path rom = kept_rom(gdir, g);
        const fs::path mod = gdir / "game" / module_filename(g);
        const fs::path exe = find_runtime_exe(g);
        if (!rom.empty() && fs::exists(mod) && !exe.empty()) {
            const int rc = spawn_and_wait(exe, {u8(rom), "--no-launcher", "--data-dir", u8(gdir), "--module", u8(mod), "--continue"});
            SDL_Quit();
            return rc;
        }
    }

    ntr::launcher::Window win("Phantom Tracks", suite::kHdFontData, suite::kHdFontSize);
    if (!win.ok()) {
        SDL_Quit();
        return 1;
    }

    for (;;) {
        std::error_code ec;
        const fs::path shared_ini_path = data_root / "shared.ini";
        const auto shared_cfg = load_ini(shared_ini_path);

        ntr::launcher::View view;
        view.app_name = "Phantom Tracks";
        view.version = NTR_BUILD_LABEL;
        view.selected_game = selected;

        for (size_t i = 0; i < games.size(); i++) {
            const auto& g = games[i];
            const fs::path gdir = data_root / "games" / g.id;
            const fs::path rom = kept_rom(gdir, g);
            const fs::path mod = gdir / "game" / module_filename(g);
            const fs::path legacy = legacy_pc_data_dir(g);
            const bool has_legacy = !legacy.empty() && fs::is_directory(legacy, ec) &&
                                    !fs::exists(gdir / "imported.marker", ec) &&
                                    (!kept_rom(legacy, g).empty() || fs::is_directory(legacy / "saves", ec));

            ntr::launcher::GameEntry ge;
            ge.id = g.id;
            ge.short_name = g.short_name;
            ge.series = g.series;
            ge.title = g.title;
            ge.art = g.art_id;
            ge.accent = g.accent_rgb;
            ge.installed = !rom.empty();
            ge.can_play = ge.installed && fs::is_regular_file(mod, ec);
            if (ge.installed) {
                const uintmax_t sz = fs::file_size(rom, ec) / (1024 * 1024);
                ge.rom_line = u8(rom.filename()) + ", " + std::to_string(sz) + " MB";
            }
            if (ge.can_play) {
                const uintmax_t msz = fs::file_size(mod, ec) / (1024 * 1024);
                ge.game_line = "Built (" + std::to_string(msz) + " MB)";
            } else {
                ge.game_line = ge.installed ? "Ready to build from ROM" : "Not installed";
            }
            const fs::path resume_path = gdir / "states" / "resume.state";
            if (fs::is_regular_file(resume_path, ec)) ge.resume_time = format_mtime(resume_path);
            ge.can_import_legacy = has_legacy;
            if (has_legacy) ge.legacy_import_line = u8(legacy);
            view.games.push_back(std::move(ge));
        }

        const auto& active_desc = games[size_t(selected)];
        const auto& active_ge = view.games[size_t(selected)];
        const fs::path active_dir = data_root / "games" / active_desc.id;
        view.short_name = active_ge.short_name;
        view.series = active_ge.series;
        view.title = active_ge.title;
        view.art = active_ge.art;
        view.accent = active_ge.accent;
        view.rom_line = active_ge.rom_line;
        view.game_line = active_ge.game_line;
        view.data_dir = u8(active_dir);
        view.resume_time = active_ge.resume_time;
        view.can_play = active_ge.can_play;

        auto merged_cfg = shared_cfg;
        for (const auto& [k, v] : load_ini(active_dir / "settings.ini")) merged_cfg[k] = v;
        view.options = build_options(merged_cfg);

        const ntr::launcher::Action act = win.run(view);
        if (act == ntr::launcher::Action::Quit) break;
        if (act == ntr::launcher::Action::SelectGame) {
            selected = std::clamp(view.selected_game, 0, int(games.size()) - 1);
            continue;
        }
        if (act == ntr::launcher::Action::Changed && win.changed_option >= 0) {
            auto game_cfg = load_ini(active_dir / "settings.ini");
            auto sh_cfg = shared_cfg;
            apply_option_change(game_cfg, win.changed_option, view.options[size_t(win.changed_option)].chosen);
            apply_option_change(sh_cfg, win.changed_option, view.options[size_t(win.changed_option)].chosen);
            save_ini(active_dir / "settings.ini", game_cfg);
            save_ini(shared_ini_path, sh_cfg);
            continue;
        }
        if (act == ntr::launcher::Action::OpenFolder) {
            open_folder_in_os(active_dir);
            continue;
        }
        if (act == ntr::launcher::Action::ImportLegacy) {
            const fs::path legacy = legacy_pc_data_dir(active_desc);
            if (copy_legacy_install(legacy, active_dir)) {
                const fs::path rom = kept_rom(active_dir, active_desc);
                if (!rom.empty()) {
                    build_game_with_progress(active_desc, active_dir, rom,
                                             active_dir / "game" / module_filename(active_desc), exe_id);
                }
            }
            continue;
        }
        if (act == ntr::launcher::Action::Uninstall) {
            const SDL_MessageBoxButtonData buttons[] = {
                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
                {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Uninstall (keep saves)"},
            };
            const std::string msg = "Remove ROM and built game for " + std::string(active_desc.title) +
                                    "?\n\nYour saves and save states in " + u8(active_dir) + " will be kept.";
            SDL_MessageBoxData mbd{};
            mbd.flags = SDL_MESSAGEBOX_WARNING;
            mbd.title = "Uninstall game";
            mbd.message = msg.c_str();
            mbd.numbuttons = 2;
            mbd.buttons = buttons;
            int btn = 0;
            if (SDL_ShowMessageBox(&mbd, &btn) && btn == 1) {
                fs::remove_all(active_dir / "rom", ec);
                fs::remove_all(active_dir / "game", ec);
                fs::remove_all(active_dir / "opt", ec);
                fs::remove_all(active_dir / "migrate", ec);
            }
            continue;
        }
        if (act == ntr::launcher::Action::Install || act == ntr::launcher::Action::ChangeRom) {
            std::string err;
            std::string picked = view.dropped_rom_path;
            if (picked.empty()) picked = pick_rom_dialog(err);
            if (picked.empty()) {
                if (!err.empty()) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ROM selection", err.c_str(), nullptr);
                continue;
            }
            const std::vector<uint8_t> bytes = read_bytes(fs::u8path(picked));
            const auto [matched_game, known] = ntr::game::identify_rom(bytes);
            if (!matched_game || !known || !known->supported) {
                const std::string sha = bytes.empty() ? "(unreadable)" : ntr::to_hex(ntr::sha1(bytes));
                const std::string msg = "That file is not a supported Phantom Hourglass or Spirit Tracks ROM.\nSHA-1: " + sha;
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Unsupported ROM", msg.c_str(), nullptr);
                continue;
            }
            // If user dropped or picked a ROM for another registered game, switch to it automatically.
            for (size_t i = 0; i < games.size(); i++) {
                if (std::strcmp(games[i].id, matched_game->id) == 0) {
                    selected = int(i);
                    break;
                }
            }
            const fs::path target_dir = data_root / "games" / matched_game->id;
            std::string code = known->game_code ? known->game_code : "";
            for (char& c : code) c = char(std::tolower(static_cast<unsigned char>(c)));
            const fs::path dst_rom = target_dir / "rom" / (code + ".nds");
            fs::remove_all(target_dir / "rom", ec);
            fs::create_directories(dst_rom.parent_path(), ec);
            fs::copy_file(fs::u8path(picked), dst_rom, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Copy failed", ec.message().c_str(), nullptr);
                continue;
            }
            build_game_with_progress(*matched_game, target_dir, dst_rom,
                                     target_dir / "game" / module_filename(*matched_game), exe_id);
            continue;
        }
        if (act == ntr::launcher::Action::Rebuild) {
            const fs::path rom = kept_rom(active_dir, active_desc);
            if (!rom.empty()) {
                build_game_with_progress(active_desc, active_dir, rom,
                                         active_dir / "game" / module_filename(active_desc), exe_id);
            }
            continue;
        }
        if (act == ntr::launcher::Action::Play || act == ntr::launcher::Action::Continue) {
            const fs::path rom = kept_rom(active_dir, active_desc);
            const fs::path mod = active_dir / "game" / module_filename(active_desc);
            const fs::path exe = find_runtime_exe(active_desc);
            if (exe.empty()) {
                const std::string msg = "Missing game runtime executable (" + exe_filename(active_desc.runtime_exe) +
                                        ") next to PhantomTracks.";
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Launch failed", msg.c_str(), nullptr);
                continue;
            }
            std::vector<std::string> args = {
                u8(rom),
                "--no-launcher",
                "--data-dir", u8(active_dir),
                "--module", u8(mod),
            };
            if (act == ntr::launcher::Action::Continue) args.push_back("--continue");
            auto it = merged_cfg.find("renderer");
            if (it != merged_cfg.end() && !it->second.empty()) {
                args.push_back("--renderer");
                args.push_back(it->second);
            }
            it = merged_cfg.find("scale");
            if (it != merged_cfg.end() && !it->second.empty()) {
                args.push_back("--scale");
                args.push_back(it->second);
            }
            it = merged_cfg.find("wide_mode");
            if (it != merged_cfg.end()) {
                if (it->second == "16:9") args.push_back("--wide");
                else if (it->second == "21:9") args.push_back("--wide21");
                else if (it->second == "16:10") args.push_back("--wide1610");
            }
            it = merged_cfg.find("textures");
            if (it != merged_cfg.end() && !it->second.empty()) {
                args.push_back("--textures");
                args.push_back(it->second);
            }
            if (merged_cfg["hd_text"] == "on") args.push_back("--hd-text");
            if (merged_cfg["interpolate"] == "on") args.push_back("--interpolate");

            win.hide();
            spawn_and_wait(exe, args);
            win.show();
        }
    }

    SDL_Quit();
    return 0;
}
