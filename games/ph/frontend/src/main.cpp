// The Legend of Zelda: Phantom Hourglass -- native recomp, the program (PC and Android).
//
// One window showing one DS screen at a time (the touch screen by default), scaled to fit at the DS's aspect ratio
// (black bars, never cropped). The mouse or a finger is the stylus. Microphone: hold M (or click the right stick) for
// generated noise, or N / BLOW for the bundled blow sample. Lid: hold C to close the DS. F1 or Esc opens the menu (PC);
// the Android app has its own (PhMenu).
// Save states: 12 slots in <data>/states (slot-NN.state, .png both screens when taken, .txt when); F5 saves to the slot
// chosen in the menu, F8 loads it. The cartridge save (the game's own saving) is never touched by them.
// Continue: quitting (and on the phone, going to the background) first writes a "resume" state (resume.state, .png,
// .txt in the same folder); --continue, the PC menu's Continue or F9 loads it. When the game saves itself later in a
// session the resume state is older than the save, so it is deleted (and written again at the next quit).
//
// The game runs on a thread of its own, which also draws, with OpenGL (gl_present.cpp; OpenGL ES on the phone): the
// runtime's GPU renderer (2x-8x) needs the context current on the thread that runs the game. The main thread handles
// the window, input, the menu's input and the save file. A phone without OpenGL ES 3.0 falls back to SDL's renderer
// on the main thread (software renderer only).
//
//   PhantomHourglass.exe <rom.nds> [--save-file F] [--data-dir D] [--input-script S] [--exit-after-frames N]
//                        [--fullscreen] [--unpaced] [--module M] [--read-only-save] [--renderer software|gpu|compute]
//                        [--scale 2|4|6|8] [--continue] [--wide] [--wide21] [--wide1610] [--textures pixels|smooth|sharp|xbr]
//                        [--fixes 0-3] [--language auto|en|fr|de|it|es] [--hd-text] [--setup] [--no-launcher]
//                        [--pad-mode auto|controller|touch] [--interpolate] [--fps-probe] [--gx-probe] [--gx-check] [--gx-dump-at-frame N]
//                        [--dev] [--load-state FILE] [--warp COURSE [MAP [ENTRANCE]]]
// --dev (or dev=1 in settings.ini, which the PC launcher's "Developer mode (testing only)" row writes): the
// developer-only test state library on the menu's Dev category ("Jump to": the
// *.state files in the data folder's teststates/, each labelled by a .txt beside it or its file name). Never shown
// otherwise. --load-state FILE: loads that state as the game starts (a path, or a name in teststates/), for scripted
// tests; it needs no --dev. --warp COURSE [MAP [ENTRANCE]]: arms the developer warp (course id or internal name from
// zeldaret/ph docs/courses.md, e.g. 28 or dngn_flame): the first exit Link takes leads there (ph_warp.hpp); no --dev
// needed. The Dev category's "Warp to" rows do the same (with --dev).
// --pad-mode: the Controls setting for this run (a scripted test starts from the defaults, Auto, which uses Button
// actions' pointer only while a controller is connected; controller: the script's D-pad and A drive the pointer).
// --interpolate: the 3D at 60 fps, blended between the game's 30 Hz scenes (runtime/src/gx_stream.cpp). The probes
// (testing, docs/TESTING.md) log how often a new 3D scene comes, how well consecutive scenes match and how many were
// interpolated or cut (--gx-probe), whether replaying a scene gives the real polygon list (--gx-check, which turns
// interpolation off), and write one scene's commands to gx_scene.txt (game data: keep it local).
// PC release builds (PH_PC_SETUP) open the launcher first (pc_launcher.cpp), unless a test, --continue or --no-launcher.
#include <SDL3/SDL.h>
#ifdef __ANDROID__
#include <SDL3/SDL_main.h>  // (SDL's Android activity calls SDL_main in libmain.so)
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "cpu_info.hpp"
#include "achievements.hpp"
#include "game_module.hpp"
#include "layout.hpp"
#include "log_file.hpp"
#include "ntr/rom.hpp"
#include "ntr/runtime.hpp"
#include "pad_input.hpp"
#include "perf_log.hpp"
#include "ph_stick.hpp"
#include "perf_hint.hpp"
#include "second_display.hpp"
#ifdef PH_PC_CLANG
#include "pc_optimizer.hpp"
#endif
// The PC data folder's name (%APPDATA%\PH-Recomp\<name>): test builds get their own (-DPH_DATA_NAME=...).
#ifndef PH_DATA_NAME
#define PH_DATA_NAME "PhantomHourglass"
#endif
#include "ph_hooks.hpp"
#include "ph_temple.hpp"
#include "ph_warp.hpp"
#include "ph_text.hpp"
#include "png.hpp"
#include "gl_present.hpp"
#include "button_map.hpp"
#include "ph_actions.hpp"
#include "ph_pad_hooks.hpp"
#ifdef __ANDROID__
#include <jni.h>

#include "game_info.hpp"
#endif
#ifndef __ANDROID__
#include "bug_report.hpp"
#include "menu.hpp"
#ifdef PH_PC_SETUP
#include <thread>

#include "embedded_toolchain.hpp"
#include "game_builder.hpp"
#include "pc_launcher.hpp"
#ifdef _WIN32
namespace ntr { std::string win_pick_rom(std::string& error); std::string win_exe_path(); }  // win_pick.cpp
#else
#include <unistd.h>
namespace ntr {
// The running program's path (Linux: /proc/self/exe; inside an AppImage, the program in its mounted image).
std::string win_exe_path() {
    char buf[4096];
    const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    return n > 0 ? std::string(buf, size_t(n)) : std::string();
}
}  // namespace ntr
#endif
#endif
#endif

namespace fs = std::filesystem;
using ntr::Layout;

namespace {

#ifdef PH_BUILD_LABEL
constexpr char kTitle[] = "The Legend of Zelda: Phantom Hourglass - " PH_BUILD_LABEL;
#else
constexpr char kTitle[] = "The Legend of Zelda: Phantom Hourglass";
#endif
constexpr int kW = 256, kH = 192;
constexpr double kFrameSeconds = 560190.0 / 33513982.0;  // one DS frame (59.8261 Hz)
constexpr int kScales[] = {2, 4, 6, 8};
constexpr int kSlots = 12;  // save state slots
constexpr int kWideExtra = 43;  // widescreen (a test): 256 + 2 x 43 = 342 pixels across 192, about 16:9
constexpr int kUltraWideExtra = 96;  // 256 + 2 x 96 = 448 pixels across 192, 21:9
constexpr int kWide1610Extra = 26;  // 256 + 2 x 26 = 308 pixels across 192, 16:10 (Steam Deck, tablets)
// Phantom Hourglass's Menu button on the touch screen (DS pixels, the HUD's bottom band, at the left): a gamepad's
// Start taps it, since the game opens its menu only by touch (issue #24).
constexpr int kMenuButtonX = 20, kMenuButtonY = 182;
constexpr int kDebugSlot = 97;  // the developer debug state (debug.state: the menu's Debug save / load)
constexpr int kTestSlot = 98;  // (load_slot_ while a developer test state loads: not a file slot)
constexpr int kResumeSlot = 99;  // the state written at quit, for Continue (resume.*)
// Migrate (PC launcher): a save state made with another ROM of this game, opened with that ROM (migrate\).
struct Migration {
    int slot = 0;  // 0: none
    fs::path rom, module;
};
constexpr uint64_t kResumeStaleFrames = 1800;  // a cartridge save after this much play makes the resume state old

// ---- save state slots: <dir>/slot-NN.state, .png (both screens, 256 x 384) and .txt (when, "MM-DD HH:MM") ----------
fs::path slot_file(const fs::path& dir, int slot, const char* ext) {
    char name[32];
    if (slot == kResumeSlot) std::snprintf(name, sizeof name, "resume.%s", ext);
    else if (slot == kDebugSlot) std::snprintf(name, sizeof name, "debug.%s", ext);
    else std::snprintf(name, sizeof name, "slot-%02d.%s", slot, ext);
    return dir / name;
}

// When the resume state was written ("" = there is none).
std::string resume_time(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(slot_file(dir, kResumeSlot, "state"), ec)) return {};
    std::ifstream f(slot_file(dir, kResumeSlot, "txt"));
    std::string t;
    if (!std::getline(f, t) || t.empty()) t = "saved";
    return t;
}

// When each slot was saved ("" = empty).
[[maybe_unused]] std::array<std::string, kSlots> slot_times(const fs::path& dir) {  // (the PC menu)
    std::array<std::string, kSlots> t;
    for (int i = 0; i < kSlots; i++) {
        std::error_code ec;
        if (!fs::exists(slot_file(dir, i + 1, "state"), ec)) continue;
        std::ifstream f(slot_file(dir, i + 1, "txt"));
        if (!std::getline(f, t[size_t(i)]) || t[size_t(i)].empty()) t[size_t(i)] = "saved";
    }
    return t;
}

std::vector<uint8_t> read_file(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// Writes through a temporary file, so a crash mid-write never leaves a half-written save.
bool write_file_atomic(const fs::path& p, const std::vector<uint8_t>& data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
        if (!f) return false;
    }
    fs::rename(tmp, p, ec);
    return !ec;
}

// ---- firmware language (DS UserData.Settings bits 0..2): -1 auto (system locale, else English) ---------------------
constexpr int kLangAuto = -1;
constexpr int kLangJa = 0, kLangEn = 1, kLangFr = 2, kLangDe = 3, kLangIt = 4, kLangEs = 5;

// Parses "auto", ISO-639 codes ("en", "fr", "es", "ja", "de", "it"), full names or DS codes 0-5; returns -2 if unknown.
int parse_language(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) start++;
    s.erase(0, start);
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (s == "auto") return kLangAuto;
    if (s == "ja" || s == "jp" || s == "japanese" || s == "0") return kLangJa;
    if (s == "en" || s == "english" || s == "1") return kLangEn;
    if (s == "fr" || s == "french" || s == "2") return kLangFr;
    if (s == "de" || s == "german" || s == "3") return kLangDe;
    if (s == "it" || s == "italian" || s == "4") return kLangIt;
    if (s == "es" || s == "spanish" || s == "5") return kLangEs;
    return -2;
}

const char* language_name(int lang) {
    switch (lang) {
        case kLangAuto: return "auto";
        case kLangJa: return "ja";
        case kLangEn: return "en";
        case kLangFr: return "fr";
        case kLangDe: return "de";
        case kLangIt: return "it";
        case kLangEs: return "es";
        default: return "en";
    }
}

uint8_t resolve_language(int lang, bool europe) {
    if (lang >= 0 && lang <= 5) return uint8_t(lang);
    int count = 0;
    if (SDL_Locale** locales = SDL_GetPreferredLocales(&count)) {
        int picked = -1;
        for (int i = 0; i < count && locales[i] && picked < 0; i++) {
            if (!locales[i]->language) continue;
            const int code = parse_language(locales[i]->language);
            // Pick the first preferred locale carried by this release: AZEE (USA) has EN/FR/ES; AZEP (Europe) adds DE/IT.
            if (code == kLangEn || code == kLangFr || code == kLangEs || (europe && (code == kLangDe || code == kLangIt)))
                picked = code;
        }
        SDL_free(locales);
        if (picked >= 0) return uint8_t(picked);
    }
    return uint8_t(kLangEn);
}

// ---- the developer test state library: teststates/*.state in the data folder -------------------------------------
// Each state's label: the first line of a .txt of the same name beside it, else the file name. Sorted by file name.
struct TestState {
    fs::path file;
    std::string label;
};

std::vector<TestState> list_test_states(const fs::path& data_dir) {
    std::vector<TestState> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(data_dir / "teststates", ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != ".state") continue;
        TestState t{e.path(), e.path().stem().string()};
        fs::path txt = e.path();
        txt.replace_extension(".txt");
        if (std::ifstream f(txt); f) {
            std::string line;
            if (std::getline(f, line) && !line.empty()) {
                if (line.back() == '\r') line.pop_back();
                if (!line.empty()) t.label = line;
            }
        }
        out.push_back(std::move(t));
    }
    std::sort(out.begin(), out.end(), [](const TestState& a, const TestState& b) { return a.file < b.file; });
    return out;
}

// ---- settings.ini: a few key=value lines --------------------------------------------------------------------------
struct Settings {
    Layout layout = Layout::Bottom;
    bool fullscreen = false;
    bool smooth = false;  // linear filtering instead of sharp pixels
    bool fps = false;
    bool gpu = true;      // the GPU renderer
    bool compute = true;  // with gpu: melonDS's compute-shader renderer (OpenGL 4.3 / GLES 3.1+)
    int scale = 4;        // its internal resolution
    int slot = 1;         // the save state slot chosen (1-12)
    int fps_corner = 1;   // the FPS counter's corner of the picture (0 top left, 1 top right, 2 bottom left, 3 bottom right)
    bool stretch = false; // the picture stretched over the whole window (else the DS's shape, with bars)
    bool stick = false;   // the analog stick moves Link (a gamepad's left stick, the phone's on-screen stick)
    bool wide = false;    // widescreen, 16:9 (a test; GPU and Compute renderers)
    int wide_mode = 1;    // 1: 16:9, 2: 21:9, 3: 16:10
    int textures = 0;     // the 3D's textures with the GPU renderer: 0 the DS's pixels, 1 smooth, 2 sharp, 3 xBR
    int fixes = 0;        // 3D fixes, bits: 1 fewer seams (GPU renderer's better polygons), 2 stable textures (no warp)
    int language = kLangAuto;  // DS firmware language: -1 auto (system locale), 0-5 explicit DS code
    bool hd_text = false; // render OBJ dialogue text with an embedded vector TrueType font
    bool interp = false;  // 3D at 60 fps: the game's 30 fps 3D blended (a test; one frame more latency)
    bool subtitles = false; // mirror top screen dialogue text as a styled balloon on touch screen
    int pad_mode = 0;      // the Controls: 0 Auto, 1 Controller, 2 Touch (menu.hpp)
    bool pad_play = true;  // Button actions: Link's sword, roll and talk on the buttons (ph_actions.hpp)
    ntr::ButtonMap buttons = ntr::default_button_map();  // the pad editor's map (button_map.hpp)
    bool perf_log = false;  // developer option: the frame timing log in log.txt too (perf_log.hpp)
    bool dev = false;       // developer mode (dev=1: the launcher's Developer mode row, or by hand; --dev for one run)
    bool dev_ok = false;    // the developer mode warning was accepted once (the launcher asks only the first time)
};

Settings load_settings(const fs::path& p) {
    Settings s;
    std::ifstream f(p);
    std::string line;
    while (std::getline(f, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "layout") s.layout = v == "top" ? Layout::Top : v == "both" ? Layout::Both : Layout::Bottom;
        else if (k == "fullscreen") s.fullscreen = v == "1";
        else if (k == "smooth") s.smooth = v == "1";
        else if (k == "fps") s.fps = v == "1";
        else if (k == "renderer") s.gpu = v == "gpu" || v == "compute", s.compute = v == "compute";
        else if (k == "scale") s.scale = std::atoi(v.c_str());
        else if (k == "slot") s.slot = std::clamp(std::atoi(v.c_str()), 1, kSlots);
        else if (k == "fps_corner") s.fps_corner = std::clamp(std::atoi(v.c_str()), 0, 3);
        else if (k == "stretch") s.stretch = v == "1";
        else if (k == "stick") s.stick = v == "1";
        else if (k == "wide") s.wide = v == "1";
        else if (k == "wide_mode") s.wide_mode = std::clamp(std::atoi(v.c_str()), 1, 3);
        else if (k == "textures") s.textures = std::clamp(std::atoi(v.c_str()), 0, 3);
        else if (k == "fixes") s.fixes = std::clamp(std::atoi(v.c_str()), 0, 3);
        else if (k == "language") {
            const int parsed = parse_language(v);
            if (parsed >= kLangAuto) s.language = parsed;
        }
        else if (k == "hd_text") s.hd_text = v == "1";
        else if (k == "interpolate") s.interp = v == "1";
        else if (k == "perf_log") s.perf_log = v == "1";
        else if (k == "dev") s.dev = v == "1";
        else if (k == "dev_ok") s.dev_ok = v == "1";
        else if (k == "subtitles") s.subtitles = v == "1";
        else if (k == "pad_play") s.pad_play = v == "1";
        else if (k == "pad_mode") s.pad_mode = std::clamp(std::atoi(v.c_str()), 0, 2);
        else if (k == "pad_map") ntr::parse_pad_map(v, s.buttons);
        else if (k == "key_map") ntr::parse_key_map(v, s.buttons);
    }
    if (std::find(std::begin(kScales), std::end(kScales), s.scale) == std::end(kScales)) s.scale = 4;
    return s;
}

void save_settings(const fs::path& p, const Settings& s) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::trunc);
    f << "# Phantom Hourglass recomp settings\n";
    f << "layout=" << (s.layout == Layout::Top ? "top" : s.layout == Layout::Both ? "both" : "bottom") << "\n";
    f << "fullscreen=" << (s.fullscreen ? 1 : 0) << "\n";
    f << "smooth=" << (s.smooth ? 1 : 0) << "\n";
    f << "fps=" << (s.fps ? 1 : 0) << "\n";
    f << "renderer=" << (s.gpu ? (s.compute ? "compute" : "gpu") : "software") << "\n";
    f << "scale=" << s.scale << "\n";
    f << "slot=" << s.slot << "\n";
    f << "fps_corner=" << s.fps_corner << "\n";
    f << "stretch=" << (s.stretch ? 1 : 0) << "\n";
    f << "stick=" << (s.stick ? 1 : 0) << "\n";
    f << "wide=" << (s.wide ? 1 : 0) << "\n";
    f << "wide_mode=" << s.wide_mode << "\n";
    f << "textures=" << s.textures << "\n";
    f << "fixes=" << s.fixes << "\n";
    f << "language=" << language_name(s.language) << "\n";
    f << "hd_text=" << (s.hd_text ? 1 : 0) << "\n";
    f << "interpolate=" << (s.interp ? 1 : 0) << "\n";
    f << "perf_log=" << (s.perf_log ? 1 : 0) << "\n";
    f << "subtitles=" << (s.subtitles ? 1 : 0) << "\n";
    f << "pad_play=" << (s.pad_play ? 1 : 0) << "\n";
    f << "pad_mode=" << s.pad_mode << "\n";
    f << "pad_map=" << ntr::pad_map_string(s.buttons) << "\n";
    f << "key_map=" << ntr::key_map_string(s.buttons) << "\n";
    if (s.dev) f << "dev=1\n";  // (developer mode: written only when on)
    if (s.dev_ok) f << "dev_ok=1\n";
}

ntr::VideoSettings video_for(const Settings& s) {
    ntr::VideoSettings v;
    v.renderer = !s.gpu ? ntr::Renderer::Software : s.compute ? ntr::Renderer::Compute : ntr::Renderer::OpenGL;
    v.scale = s.gpu ? s.scale : 1;
#ifdef __ANDROID__
    if (s.compute) v.scale = std::min(v.scale, 4);  // (its tile memory at 6x: some 300 MB of a phone's graphics memory)
#endif
    v.wide_extra = !s.gpu || !s.wide ? 0 : s.wide_mode == 2 ? kUltraWideExtra : s.wide_mode == 3 ? kWide1610Extra : kWideExtra;
    v.hud_edges = v.wide_extra > 0;  // the HUD at the wide picture's edges (touches on it are mapped back: to_ds)
    v.hud_sides = v.hud_edges;       // (the rupee count with its icon, the menu bar with the Menu button)
    v.hud_profile.hearts_top_left = true;  // (the Menu button at the left)
    v.texture_smoothing = s.textures == 1 ? ntr::TextureSmoothing::Smooth
                          : s.textures == 2 ? ntr::TextureSmoothing::Sharp
                          : s.textures == 3 ? ntr::TextureSmoothing::Xbr : ntr::TextureSmoothing::Off;
    v.better_polygons = (s.fixes & 1) != 0;  // (seams between polygons in upscaled 3D)
    v.stable_textures = (s.fixes & 2) != 0;  // (textures the DS bends with the view, smeared)
    v.interpolate = s.interp;  // (all renderers: the 3D's matrices are blended before it is drawn)
    return v;
}

// ---- --input-script: scripted input and screenshots for unattended tests --------------------------------------------
//   <frame> press A+Up [frames]   <frame> touch x,y [frames]   <frame> blow [frames]   <frame> shot file.png
//   <frame> savestate N   <frame> loadstate N   <frame> quit
struct ScriptStep {
    uint64_t frame = 0, frames = 4;
    uint32_t buttons = 0;
    int tx = -1, ty = -1;
    std::string shot;
    bool quit = false;
    bool blow = false;  // the microphone hears blowing
    int save_slot = 0, load_slot = 0;  // savestate N / loadstate N
};

uint32_t button_bit(std::string name) {
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    static const std::map<std::string, uint32_t> kBits = {
        {"a", ntr::KeyA}, {"b", ntr::KeyB}, {"x", ntr::KeyX}, {"y", ntr::KeyY}, {"l", ntr::KeyL}, {"r", ntr::KeyR},
        {"start", ntr::KeyStart}, {"select", ntr::KeySelect}, {"up", ntr::KeyUp}, {"down", ntr::KeyDown},
        {"left", ntr::KeyLeft}, {"right", ntr::KeyRight}};
    const auto it = kBits.find(name);
    return it == kBits.end() ? 0 : it->second;
}

bool load_script(const fs::path& p, std::vector<ScriptStep>& out, std::string& error) {
    std::ifstream f(p);
    if (!f) return error = "cannot read " + p.string(), false;
    std::string line;
    int n = 0;
    while (std::getline(f, line)) {
        n++;
        if (const auto h = line.find('#'); h != std::string::npos) line.erase(h);
        std::istringstream ss(line);
        ScriptStep s;
        std::string cmd, arg;
        if (!(ss >> s.frame)) continue;
        ss >> cmd;
        if (cmd == "quit") {
            s.quit = true;
        } else if (cmd == "blow") {
            s.blow = true;
            uint64_t frames;
            if (ss >> frames) s.frames = frames;
        } else if (cmd == "savestate" || cmd == "loadstate") {
            int slot = 0;
            if (!(ss >> slot) || slot < 1 || slot > kSlots)
                return error = p.string() + ":" + std::to_string(n) + ": " + cmd + " needs a slot 1-12", false;
            (cmd == "savestate" ? s.save_slot : s.load_slot) = slot;
        } else if (cmd == "shot") {
            std::getline(ss >> std::ws, s.shot);
        } else if (cmd == "press" || cmd == "touch") {
            ss >> arg;
            if (cmd == "press") {
                std::stringstream parts(arg);
                std::string b;
                while (std::getline(parts, b, '+')) {
                    const uint32_t bit = button_bit(b);
                    if (!bit) return error = p.string() + ":" + std::to_string(n) + ": unknown button " + b, false;
                    s.buttons |= bit;
                }
            } else if (std::sscanf(arg.c_str(), "%d,%d", &s.tx, &s.ty) != 2) {
                return error = p.string() + ":" + std::to_string(n) + ": touch needs x,y", false;
            }
            uint64_t frames;
            if (ss >> frames) s.frames = frames;
        } else {
            return error = p.string() + ":" + std::to_string(n) + ": unknown step " + cmd, false;
        }
        out.push_back(s);
    }
    return true;
}

// ---- what the main thread and the game thread share ---------------------------------------------------------------
struct Shared {
    // Input, written by the main thread.
    std::atomic<uint32_t> held{0};
    std::atomic<uint32_t> pressed{0};  // went down since the game thread last took them (taps shorter than a frame)
    std::atomic<bool> touching{false};
    std::atomic<int> touch_x{0}, touch_y{0};
    std::atomic<bool> fast_forward{false};
    std::atomic<bool> blow{false};  // the player's "blow into the mic" input is held
    std::atomic<bool> blow_sample{false};
    std::atomic<bool> stick_on{false};       // the analog stick moves Link (ph_stick.hpp)
    std::atomic<bool> pad_play{false};       // the buttons act (ph_actions.hpp): on, and the ROM not patched
    std::atomic<int> stick_x{0}, stick_y{0};  // where it is, -1000..1000 (y down)
    std::atomic<int> pointer_stick_x{0}, pointer_stick_y{0};  // the stick for the pointer (always, -1000..1000)
    // Button actions' pointer is up (ph_actions.hpp): with the top screen alone shown, the touch screen is shown
    // instead meanwhile (the pointer is there), and the top one again after - one screen, a controller, the whole game.
    std::atomic<bool> pointer_shown{false};
    std::atomic<bool> pad_connected{false};
    std::atomic<int> pad_mode{0};  // the Controls setting: 0 Auto, 1 Controller (always the pointer), 2 Touch (never)  // a controller is connected (the pointer is drawn only then, or once used)
    // Widescreen as drawn: the extra pixels each side of the wide screen (0: none), and its layer (0 top, 1 bottom).
    std::atomic<int> wide_extra{0}, wide_layer{1};
    std::mutex hud_mutex;  // the HUD clusters moved to the edges in the frame shown (ntr::to_ds)
    std::array<ntr::HudMove, 32> hud{};
    int hud_count = 0;
    std::atomic<bool> quit{false};
    std::atomic<bool> paused{false};  // the app is in the background (Android): the game waits
    std::atomic<bool> resume_done{false};  // the resume state asked for at quit / going to the background is written (or failed)
    std::atomic<bool> background_event{false}, foreground_event{false};

    // The last finished frame from the software renderer, both screens stacked (top, then bottom).
    std::mutex frame_mutex;
    std::vector<uint32_t> frame = std::vector<uint32_t>(size_t(kW) * kH * 2, 0xFF000000u);
    bool frame_new = false;

    // What the game thread draws (PC): the screens shown, the filter, the menu; and the renderer asked for.
    std::mutex view_mutex;
    Settings view;
    bool menu_open = false;
    bool europe = false;
    bool rom_patched = false;  // (the menu says why Button actions are off)
    int menu_selected = 0;
    int menu_page = 0;
    int menu_category = 0;
    int menu_capture = -1;     // (the pad editor)
    int menu_bind_focus = 0;
    int menu_ach_filter = 0;
    int menu_ach_scroll = 0;
    bool menu_ach_reset_confirm = false;
    bool video_dirty = false;
    ph::Achievements achievements;
    std::atomic<bool> gpu_failed{false};  // the GPU renderer could not start
    std::atomic<bool> compute_failed{false};  // the compute renderer was asked for and cannot run (the OpenGL one does)
    std::atomic<int> gl_display{0};       // 1: the game thread draws with OpenGL; -1: it cannot (phone fallback)
    std::atomic<bool> shot_request{false};
    fs::path shot_dir;

    // Save states: a slot to save to or load (1-12, 0 none), asked for by the main thread or the phone's menu; a line
    // of text shown over the game for a moment ("Saved to slot 3"); a count of changes to the slots' files.
    std::atomic<int> state_save{0}, state_load{0};
    fs::path state_dir;
    // A test state to load (developer: the menu's Jump to, or --load-state), by the main thread; empty: none.
    std::mutex test_state_mutex;
    fs::path test_state_load;
    // The menu's developer rows (dev, the test states, debug, warp) as the main thread last built them: the game
    // thread draws the menu from its own state, which has none of them.
#ifndef __ANDROID__
    std::mutex dev_menu_mutex;
    ntr::MenuState dev_menu{};
#endif
    // Developer debug (menu.hpp): the overlay and its fixed lines (ROM, build), the speed, the pause and frame advance.
    std::atomic<bool> debug_overlay{false}, debug_hold{false}, debug_step{false};
    std::atomic<int> debug_speed{0};
    std::string debug_about;  // (set before the game thread starts)
    std::mutex note_mutex;
    std::string note;
    uint64_t note_until = 0;
    std::atomic<int> states_version{0};
    void say(const std::string& text, uint64_t ms = 2500) {
        std::fprintf(stderr, "state: %s\n", text.c_str());
        std::lock_guard<std::mutex> lock(note_mutex);
        note = text;
        note_until = SDL_GetTicks() + ms;
    }
    std::string current_note() {
        std::lock_guard<std::mutex> lock(note_mutex);
        return SDL_GetTicks() < note_until ? note : std::string();
    }

    // The cartridge save memory as the game last wrote it.
    std::mutex save_mutex;
    std::vector<uint8_t> save;
    bool save_dirty = false;
    bool save_backup_pending = false;  // a state was loaded: the file is kept once before the game's next save

    std::atomic<int> started{0};  // 1: the game is running; -1: it could not start (start_error)
    std::string start_error;
    std::atomic<bool> game_done{false};
    int exit_code = 0;
};

#ifdef __ANDROID__
// SDL's Android application lifecycle events are delivered to event watches, not the SDL_PollEvent queue.
bool SDLCALL watch_android_lifecycle(void* userdata, SDL_Event* event) {
    auto& shared = *static_cast<Shared*>(userdata);
    switch (event->type) {
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
        case SDL_EVENT_DID_ENTER_BACKGROUND:
            if (!shared.paused.exchange(true)) shared.resume_done = false;
            shared.background_event = true;
            std::fprintf(stderr, "android: lifecycle background event %u\n", unsigned(event->type));
            break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            shared.foreground_event = true;
            shared.paused = false;
            std::fprintf(stderr, "android: lifecycle foreground event\n");
            break;
        default:
            break;
    }
    return true;
}
#endif

class Host final : public ntr::Host {
public:
    Host(Shared& s, SDL_Window* window, SDL_AudioStream* audio, std::vector<ScriptStep> script, uint64_t exit_after,
         bool unpaced)
        : s_(s), window_(window), audio_(audio), script_(std::move(script)), exit_after_(exit_after), unpaced_(unpaced) {}

    void attach(ntr::Runtime* rt) { rt_ = rt; }
    // Continue: load the resume state as soon as the game runs. `resume`: write one when the app quits or goes to the
    // background (not in scripted test runs).
    void set_resume(bool continue_at_start, bool resume) { continue_ = continue_at_start, resume_ = resume; }
    void set_start_slot(int slot) { start_slot_ = slot; }  // (Migrate: that slot as soon as the game runs)
    void set_gl(ntr::GlPresenter* gl) { gl_ = gl; }

    bool on_frame(const ntr::Frame& frame) override {
        const uint64_t f = ++frames_;
        if (rt_) s_.achievements.tick(*rt_, SDL_GetTicks());
        last_ = frame;
        have_last_ = true;
        if (frame.top && frame.bottom) {
            std::lock_guard<std::mutex> lock(s_.frame_mutex);
            std::memcpy(s_.frame.data(), frame.top, sizeof(uint32_t) * kW * kH);
            std::memcpy(s_.frame.data() + kW * kH, frame.bottom, sizeof(uint32_t) * kW * kH);
            s_.frame_new = true;
        }
        // The frame timing log (perf_log.hpp): the game's part and melonDS's rendering, then the picture and its swap.
        perf_.game = std::max(0.0, frame.emu_ms - frame.render_ms), perf_.render = frame.render_ms;
        perf_.draw = perf_.swap = 0;
        perf_cutscene_ = frame.gl_texture && frame.hud_absent > 20;  // (the HUD gone: a cutscene)
        if (gl_ && !s_.paused.load()) {
            const uint64_t draw_start = SDL_GetTicksNS();
            draw(frame);  // (in the background the window may be gone)
            perf_.swap = gl_->last_swap_ms();
            perf_.draw = std::max(0.0, double(SDL_GetTicksNS() - draw_start) / 1e6 - perf_.swap);
        }

        // Input for the next frame: the player's, plus any script steps active then.
        // (A scripted run takes only the script's input, so it does the same thing whatever happens in the window.)
        const bool live = script_.empty();
        uint32_t held = live ? s_.held.load() : 0;
        uint32_t pressed = s_.pressed.exchange(0);
        if (!live) pressed = 0;
        bool touching = live && s_.touching.load();
        int tx = s_.touch_x.load(), ty = s_.touch_y.load();
        bool blow = live && s_.blow.load();
        bool blow_sample = live && s_.blow_sample.load();
        bool quit = false;
        for (const ScriptStep& st : script_) {
            if (st.frame == f) {
                if (st.quit) quit = true;
                if (!st.shot.empty()) shot(st.shot);
                if (st.save_slot) s_.state_save = st.save_slot;
                if (st.load_slot) s_.state_load = st.load_slot;
            }
            if (f >= st.frame && f < st.frame + st.frames) {
                held |= st.buttons;
                if (f == st.frame) pressed |= st.buttons;
                if (st.tx >= 0) touching = true, tx = st.tx, ty = st.ty;
                if (st.blow) blow = true;
            }
        }
        // Button actions (ph_actions.hpp): the game's own code reads the player's buttons where it reads the stylus
        // (ph_pad_hooks.cpp); the game itself no longer sees them as buttons, but for Select's screens.
        const bool pad_play = s_.pad_play.load();
        // Where Link cannot move (the game's screens, a conversation): the pointer on the touch screen instead.
        const uint32_t pc = rt_->peek32(0x027E0FB8);  // gPlayerControl; +0x7C: Link moves this frame
        const bool link_free = pc >= 0x02000000 && pc < 0x02400000 && (rt_->peek32(pc + 0x7C) & 0xFF) != 0;
        // (L or R held: an item held ready - its pointer starts on Link)
        const bool item = pad_play && link_free && (held & (ntr::KeyL | ntr::KeyR));
        // (the Controls setting: Touch never uses the pointer; Controller always shows it)
        const int mode = s_.pad_mode.load();
        // (Auto: only while a controller is connected - with none, the on-screen buttons and touch alone, as in Touch;
        // the pointer, hidden, would otherwise still take the on-screen A and D-pad)
        const bool pointer_on = mode == 1 || (mode == 0 && s_.pad_connected.load());
        const bool pointing = pad_play && pointer_on && (!link_free || item);
        if (item && !pointer_.shown())
            if (int lx = 0, ly = 0; ph::padhooks::link_on_screen(lx, ly)) pointer_.place(float(lx), float(ly));
        if (pointing != pointer_.shown() && ph::padhooks::debug())
            std::fprintf(stderr, "pad: pointer %s (frame %llu)\n", pointing ? "on" : "off", (unsigned long long)f);
        const ph::actions::Pointer::Touch pt = pointer_.step(
            pointing, held, pressed, live ? float(s_.pointer_stick_x.load()) / 1000.0f : 0.0f,
            live ? float(s_.pointer_stick_y.load()) / 1000.0f : 0.0f, item);
        ph::padhooks::set_active(pad_play && !pointing);
        ph::padhooks::set_stick(live ? float(s_.pointer_stick_x.load()) / 1000.0f : 0.0f,
                                live ? float(s_.pointer_stick_y.load()) / 1000.0f : 0.0f);
        ph::padhooks::set_buttons(held, pressed);
        if (pad_play) play_.step(held, pressed);
        else play_.reset();
        s_.pointer_shown = pointer_.visible(pointer_on);
        if (pt.on && !touching) touching = true, tx = pt.x, ty = pt.y;
        if (int x = 0, y = 0; ph::padhooks::tap(x, y) && !touching) touching = true, tx = x, ty = y;  // (A: a tap)
        if (live && s_.stick_on.load() && !pad_play) {  // (a finger on the touch screen comes first; with Button
                                                          // actions the stick is theirs, ph_pad_hooks.cpp)
            const float sx = touching ? 0.0f : float(s_.stick_x.load()) / 1000.0f;
            const float sy = touching ? 0.0f : float(s_.stick_y.load()) / 1000.0f;
            int x = 0, y = 0;
            if (stick_.touch_for(*rt_, sx, sy, x, y)) touching = true, tx = x, ty = y;
        }
        if (s_.shot_request.exchange(false)) {
            std::error_code ec;
            fs::create_directories(s_.shot_dir, ec);
            shot((s_.shot_dir / ("shot-" + std::to_string(SDL_GetTicks()) + ".png")).string());
        }
        if (continue_ && f == 2) continue_ = false, start_load(kResumeSlot);
        if (start_slot_ && f == 2) {
            const int slot = start_slot_;
            start_slot_ = 0;
            start_load(slot);
        }
        if (const int slot = s_.state_save.exchange(0)) start_save(slot);
        if (const int slot = s_.state_load.exchange(0)) start_load(slot);
        {
            fs::path test;
            {
                std::lock_guard<std::mutex> lock(s_.test_state_mutex);
                if (!load_slot_) test.swap(s_.test_state_load);
            }
            if (!test.empty()) start_load_test(test);
        }
        if (blow != last_blow_ && ph::padhooks::debug()) std::fprintf(stderr, "pad: blow %s\n", blow ? "on" : "off");
        last_blow_ = blow;
        ntr::set_mic_blow(blow);
        ntr::set_mic_sample(blow_sample);
        ph::warp::frame([this](uint32_t a) { return rt_->peek32(a); });  // (where Link is: the debug overlay)
        if (const uint32_t picker = ph::temple::frame([this](uint32_t a) { return rt_->peek32(a); }, live ? held | pressed : 0u))
            held &= ~picker, pressed &= ~picker;  // (the temple hall's floor picker takes L and R)
        rt_->set_buttons(held, pressed);
        if (touching)
            rt_->touch(std::clamp(tx, 0, kW - 1), std::clamp(ty, 0, kH - 1));
        else
            rt_->release_touch();

        // Benchmark (--unpaced --exit-after-frames N, e.g. with --continue): the time from frame 120 (the resume
        // state has loaded) to the last frame, in the log.
        if (exit_after_ && f == 120) bench_start_ns_ = SDL_GetTicksNS();
        if (exit_after_ && f >= exit_after_ && bench_start_ns_ && f > 120) {
            const double s = double(SDL_GetTicksNS() - bench_start_ns_) / 1e9;
            SDL_Log("bench: %llu frames in %.3f s = %.1f fps", (unsigned long long)(f - 120), s, double(f - 120) / s);
        }
        if (quit || (exit_after_ && f >= exit_after_)) return false;
        if (s_.paused.load() && resume_ && !s_.resume_done.load()) {
            // Android, going to the background (where the app may be killed): first the resume state, a frame or
            // two more of the game (not drawn, without input), then the wait below.
            if (!save_slot_) start_save(kResumeSlot);
            if (save_slot_ == kResumeSlot) {
                pace();
                return !s_.quit.load();
            }
        }
        if (s_.paused.load()) {  // (Android: the window's surface goes in the background)
            if (gl_) {
                ntr::second::release();  // (Java may take its window away while the game waits: it does not wait for us)
                gl_->release();
            }
            while (s_.paused.load() && !s_.quit.load()) SDL_Delay(50);
            if (gl_ && !gl_->acquire()) {
                std::string error;
                if (gl_->recover(error)) {
                    std::fprintf(stderr, "video: Android GL context recovered; using software renderer for this run\n");
                    rt_->set_video(ntr::VideoSettings{});
                    s_.gpu_failed = true;
                } else {
                    std::fprintf(stderr, "video: could not recover Android GL context: %s\n", error.c_str());
                    s_.quit = true;
                }
            }
        }
        pace();
        return !s_.quit.load();
    }

    void on_audio(const int16_t* samples, size_t frames) override {
        if (!audio_ || unpaced_ || ntr::pad::unpaced.load() || s_.fast_forward.load() || s_.debug_speed.load() != 0) return;
        // Keep at most ~100 ms queued: if the output falls behind (a hitch), drop rather than lag.
        const int queued = SDL_GetAudioStreamQueued(audio_);
        ntr::perf::audio(double(queued) * 1000.0 / (48000.0 * 4), queued > 48000 * 4 / 10);
        if (queued > 48000 * 4 / 10) return;
        SDL_PutAudioStreamData(audio_, samples, int(frames * 2 * sizeof(int16_t)));
    }

    void on_save(const uint8_t* data, size_t size) override {
        {
            std::lock_guard<std::mutex> lock(s_.save_mutex);
            s_.save.assign(data, data + size);
            s_.save_dirty = true;
        }
        // The game saved itself after a while of play: a resume state from before is older than the save now, and
        // continuing from it would go back before that save. (A save right at the start is not that.)
        if (frames_ > kResumeStaleFrames && !resume_cleared_) {
            resume_cleared_ = true;
            std::error_code ec;
            for (const char* ext : {"state", "png", "txt"}) fs::remove(slot_file(s_.state_dir, kResumeSlot, ext), ec);
            s_.states_version++;
        }
    }

    void on_state_saved(std::vector<uint8_t> state) override {
        const int slot = save_slot_;
        save_slot_ = 0;
        if (!slot) return;
        if (slot == kResumeSlot) {
            // Quitting goes on, written or not. (The main thread ends the game only after this returns.)
            s_.resume_done = true;
            if (state.empty()) return (void)std::fprintf(stderr, "state: no moment for the resume state\n");
        }
        if (resume_pending_) resume_pending_ = false, s_.state_save = kResumeSlot;  // (asked for during this one)
        if (state.empty()) return s_.say("Could not save now: try again in a moment");
        if (!write_file_atomic(slot_file(s_.state_dir, slot, "state"), state))
            return s_.say("Could not write slot " + std::to_string(slot));
        if (!thumb_.empty()) ntr::write_png(slot_file(s_.state_dir, slot, "png").string(), thumb_.data(), kW, kH * 2);
        const std::time_t now = std::time(nullptr);
        char when[32] = "saved";
        if (const std::tm* t = std::localtime(&now)) std::strftime(when, sizeof when, "%m-%d %H:%M", t);
        std::ofstream(slot_file(s_.state_dir, slot, "txt"), std::ios::trunc) << when << "\n";
        s_.states_version++;
        if (slot == kResumeSlot) {
            resume_cleared_ = false;  // (a new one: the next cartridge save makes it old again)
            return (void)std::fprintf(stderr, "state: resume state written (for Continue)\n");
        }
        s_.say("Saved to slot " + std::to_string(slot));
    }

    void on_state_loaded(bool ok, const std::string& error) override {
        const int slot = load_slot_;
        load_slot_ = 0;
        if (ok) {  // (the state brought its own save memory: the next save the game makes replaces the file)
            std::lock_guard<std::mutex> lock(s_.save_mutex);
            s_.save_backup_pending = true;
        }
        if (ok) ph::hd_text_reset();
        if (ok) s_.achievements.on_state_loaded();
        std::string why = error;
#ifdef PH_PC_SETUP
        if (!ok && why.rfind("made with another ROM", 0) == 0)
            why += ". Migrate in the launcher (Settings, Game files) brings its progress over";
#endif
        if (slot == kResumeSlot) return s_.say(ok ? "Continued from where you left off" : "Could not continue: " + why);
        if (slot == kDebugSlot) return s_.say(ok ? "Debug state loaded" : "Debug state not loaded: " + why);
        if (slot == kTestSlot) return s_.say(ok ? "Test state " + test_name_ : "Test state " + test_name_ + " not loaded: " + why);
        s_.say(ok ? "Loaded slot " + std::to_string(slot) : "Slot " + std::to_string(slot) + " not loaded: " + why);
    }

private:
    // A save state of the frame being shown: its picture now, the state itself when the game gives a moment.
    void start_save(int slot) {
        if (save_slot_) {  // (one at a time; the resume state right after)
            if (slot == kResumeSlot) resume_pending_ = true;
            return;
        }
        std::vector<uint32_t> pixels;
        int w = kW, h = kH * 2;
        screens(pixels, w, h);
        thumb_.assign(size_t(kW) * kH * 2, 0xFF000000u);  // at the DS's resolution whatever the renderer's
        if (w > 0 && h > 0 && pixels.size() >= size_t(w) * size_t(h))
            for (int y = 0; y < kH * 2; y++)
                for (int x = 0; x < kW; x++)
                    thumb_[size_t(y) * kW + size_t(x)] = pixels[size_t(y * h / (kH * 2)) * size_t(w) + size_t(x * w / kW)];
        save_slot_ = slot;
        std::fprintf(stderr, "state: saving to slot %d (at the game's next moment)\n", slot);
        rt_->request_save_state();
    }

    void start_load(int slot) {
        if (load_slot_) return;
        std::vector<uint8_t> data = read_file(slot_file(s_.state_dir, slot, "state"));
        if (data.empty())
            return s_.say(slot == kResumeSlot ? std::string("Nothing to continue from")
                                              : "Slot " + std::to_string(slot) + " is empty");
        load_slot_ = slot;
        std::fprintf(stderr, "state: loading slot %d (%zu KB)\n", slot, data.size() / 1024);
        rt_->request_load_state(std::move(data));
    }

    // A developer test state (teststates/, or --load-state): any file, not a slot.
    void start_load_test(const fs::path& file) {
        std::vector<uint8_t> data = read_file(file);
        if (data.empty()) return s_.say("Test state not loaded: cannot read " + file.filename().string());
        load_slot_ = kTestSlot;
        test_name_ = file.stem().string();
        std::fprintf(stderr, "state: loading test state %s (%zu KB)\n", file.string().c_str(), data.size() / 1024);
        rt_->request_load_state(std::move(data));
    }

    // Both screens of the frame being shown, stacked (at the renderer's resolution).
    void screens(std::vector<uint32_t>& pixels, int& w, int& h) {
        if (gl_ && have_last_ && gl_->read_screens(last_, pixels, w, h)) return;
        std::lock_guard<std::mutex> lock(s_.frame_mutex);
        pixels = s_.frame;
        w = kW, h = kH * 2;
    }

    // Both screens of the frame being shown, stacked, as a PNG (at the renderer's resolution).
    void shot(const std::string& path) {
        std::vector<uint32_t> pixels;
        int w = kW, h = kH * 2;
        screens(pixels, w, h);
        if (!ntr::write_png(path, pixels.data(), w, h)) std::fprintf(stderr, "screenshot: cannot write %s\n", path.c_str());
    }

    // Shows the frame (and the FPS counter, a note, the PC's menu) and applies a renderer change asked for in the menu.
    void draw(const ntr::Frame& frame, bool count_game_frame = true) {
        Settings view;
        bool menu_open, video_dirty, ach_reset_confirm = false;
        int selected, page, category = 0, ach_filter = 0, ach_scroll = 0, capture = -1, bind_focus = 0;
        {
            std::lock_guard<std::mutex> lock(s_.view_mutex);
            view = s_.view;
            menu_open = s_.menu_open;
            selected = s_.menu_selected;
            page = s_.menu_page;
            category = s_.menu_category;
            capture = s_.menu_capture;
            bind_focus = s_.menu_bind_focus;
            ach_filter = s_.menu_ach_filter;
            ach_scroll = s_.menu_ach_scroll;
            ach_reset_confirm = s_.menu_ach_reset_confirm;
            (void)selected, (void)page, (void)ach_filter, (void)ach_scroll, (void)ach_reset_confirm, (void)capture,
                (void)bind_focus;
            video_dirty = s_.video_dirty;
            s_.video_dirty = false;
        }
        {  // The frame timing log's context: what draws, and whether a cutscene plays (perf_log.hpp).
            std::string r = !frame.gl_texture ? std::string("Software") : std::string(view.compute ? "Compute " : "OpenGL ") +
                            std::to_string(frame.scale) + "x" + (frame.wide_extra ? " wide" : "") + (view.interp ? " 60fps-3D" : "");
            if (r != perf_renderer_ || perf_cutscene_ != perf_context_cutscene_) {
                perf_renderer_ = r, perf_context_cutscene_ = perf_cutscene_;
                ntr::perf::set_context(r, perf_cutscene_);
            }
        }
        if (video_dirty) {
            const ntr::VideoSettings vs = video_for(view);
            ph::set_wide_extra(vs.wide_extra);
            rt_->set_video(vs);
            video_asked_ = frames_;
        }
        if (!gl_->can_display(frame)) {
            if (!s_.gpu_failed.exchange(true)) {
                std::fprintf(stderr, "video: Android renderer resources were lost; using software renderer for this run\n");
                rt_->set_video(ntr::VideoSettings{});
            }
            return;
        }
        // A GPU renderer that could not start falls back to software: say so in the menu. (The runtime switches
        // between frames, so until a couple of frames after a change it still reports the renderer it had.)
        if (view.gpu && rt_->video().renderer == ntr::Renderer::Software && frames_ > video_asked_ + 2)
            s_.gpu_failed = true;
        if (frames_ > video_asked_ + 2)
            s_.compute_failed = view.gpu && view.compute && rt_->video().renderer == ntr::Renderer::OpenGL;

        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        const float ui = std::max(1.0f, SDL_GetWindowDisplayScale(window_));
        const int extra = view.wide ? frame.wide_extra : 0;  // (0 until the renderer has made the change)
        s_.wide_extra = extra;
        s_.wide_layer = frame.wide_layer;
        std::array<ntr::HudMove, 32> frame_hud{};
        int frame_hud_count = 0;
        {
            std::lock_guard<std::mutex> lock(s_.hud_mutex);
            s_.hud_count = extra ? frame.hud_moves : 0;
            frame_hud_count = s_.hud_count;
            for (int i = 0; i < s_.hud_count; i++) {
                const auto& m = frame.hud_move[i];
                s_.hud[size_t(i)] = {m.x0, m.y0, m.x1, m.y1, m.dx};
                frame_hud[size_t(i)] = s_.hud[size_t(i)];
            }
        }
        // A second display (dual-screen handhelds, second_display.hpp): one screen there, the other in the window,
        // whatever the layout asked for. Drawn first, into its own EGL surface; then SDL's window is current again.
        ntr::Views v;
        int second_w = 0, second_h = 0;
        const bool two_displays = ntr::second::begin(second_w, second_h);
        if (two_displays) {
            const ntr::DualViews d = ntr::compute_views_dual(float(w), float(h), float(second_w), float(second_h),
                                                           ntr::second::layer(), view.stretch, extra, frame.wide_layer);
            v = d.views;
            const int sl = d.second_layer;
            gl_->begin(second_w, second_h);
            gl_->screen(frame, sl, d.second, view.smooth, extra > 0);
            const bool wide_here = extra > 0 && frame.wide_layer == sl;
            gl_->draw_hd_text(sl, d.second, wide_here ? extra : 0, wide_here ? frame_hud.data() : nullptr,
                              wide_here ? frame_hud_count : 0);
            ntr::second::end();
        } else {
            const Layout shown = view.layout == Layout::Top && s_.pointer_shown.load() ? Layout::Bottom : view.layout;
            v = ntr::compute_views(float(w), float(h), shown, view.stretch, extra, frame.wide_layer);
        }
        gl_->begin(w, h);
        if (v.top_shown) {
            gl_->screen(frame, 0, v.top, view.smooth, extra > 0);
            const bool wide_top = extra > 0 && frame.wide_layer == 0;
            gl_->draw_hd_text(0, v.top, wide_top ? extra : 0, wide_top ? frame_hud.data() : nullptr,
                              wide_top ? frame_hud_count : 0);
        }
        if (v.bottom_shown) {
            gl_->screen(frame, 1, v.bottom, view.smooth, extra > 0);
            const bool wide_bot = extra > 0 && frame.wide_layer == 1;
            gl_->draw_hd_text(1, v.bottom, wide_bot ? extra : 0, wide_bot ? frame_hud.data() : nullptr,
                              wide_bot ? frame_hud_count : 0);
            if (!v.top_shown && view.subtitles) {
                gl_->draw_top_subtitles_on_bottom(v.bottom, wide_bot ? extra : 0, ui);
            }
            if (s_.pointer_shown.load()) {  // Button actions' pointer: a ring with a dot, dark edged
                const float sx = v.bottom.w / (256.0f + 2.0f * float(wide_bot ? extra : 0)), sy = v.bottom.h / 192.0f;
                const float cx = v.bottom.x + (pointer_.x() + float(wide_bot ? extra : 0)) * sx;
                const float cy = v.bottom.y + pointer_.y() * sy;
                const float u = std::max(1.0f, sy);  // one DS pixel
                auto ring = [&](float r, float t, uint32_t argb) {
                    gl_->fill({cx - r, cy - r, 2 * r, t}, argb);
                    gl_->fill({cx - r, cy + r - t, 2 * r, t}, argb);
                    gl_->fill({cx - r, cy - r, t, 2 * r}, argb);
                    gl_->fill({cx + r - t, cy - r, t, 2 * r}, argb);
                };
                ring(6.0f * u, 3.0f * u, 0xC0000000u);
                ring(5.0f * u, 1.0f * u, 0xFFFFFFFFu);
                gl_->fill({cx - 1.5f * u, cy - 1.5f * u, 3.0f * u, 3.0f * u}, 0xC0000000u);
                gl_->fill({cx - 0.5f * u, cy - 0.5f * u, 1.0f * u, 1.0f * u}, 0xFFFFFFFFu);
            }
        }
        // The minimap: the screen not shown, small, where the phone's pad put it (ntr::pad::map_*), like a game's
        // corner map. The same picture as that screen would show, kept to its own shape inside the rectangle.
        // (Hidden while the game shows no HUD for half a second: cutscenes. DsPad hides its frame too.)
        ntr::pad::map_hidden.store(frame.hud_absent >= 30 || two_displays);  // (two displays: each shows its screen)
        if (v.top_shown != v.bottom_shown && !two_displays && ntr::pad::map_w.load() > 0 && ntr::pad::map_h.load() > 0 && frame.hud_absent < 30) {
            const int layer = v.top_shown ? 1 : 0;
            const int layer_extra = layer == frame.wide_layer ? extra : 0;
            const float aspect = (256.0f + 2.0f * float(layer_extra)) / 192.0f;
            const float bx = float(ntr::pad::map_x.load()), by = float(ntr::pad::map_y.load());
            const float bw = float(ntr::pad::map_w.load()), bh = float(ntr::pad::map_h.load());
            ntr::Rect r{bx, by, bw, bh};
            if (bw / bh > aspect) r.w = bh * aspect, r.x = bx;  // (anchored to the corner it sits in: left and bottom)
            else r.h = bw / aspect, r.y = by + bh - r.h;
            // A text box under it (dialogue, a choice): the minimap goes up, just above the highest such box.
            {
                const ntr::Rect& main_r = v.top_shown ? v.top : v.bottom;
                const int main_layer = v.top_shown ? 0 : 1;
                const int main_extra = main_layer == frame.wide_layer ? extra : 0;
                const float mx = main_r.w / (256.0f + 2.0f * float(main_extra)), my = main_r.h / 192.0f;
                std::vector<ph::TextBox> boxes;
                ph::text_boxes(main_layer, boxes);
                float bottom = r.y + r.h;
                for (const ph::TextBox& b : boxes) {
                    const float x0 = main_r.x + (b.x0 + float(main_extra)) * mx, x1 = main_r.x + (b.x1 + float(main_extra)) * mx;
                    const float y0 = main_r.y + b.y0 * my, y1 = main_r.y + b.y1 * my;
                    if (x0 < r.x + r.w && x1 > r.x && y0 < bottom && y1 > r.y) bottom = std::min(bottom, y0 - 6.0f);
                }
                const float dy = std::min(0.0f, std::max(bottom - r.h, 0.0f) - r.y);
                r.y += dy;
                ntr::pad::map_dy.store(int(std::lround(dy)));
            }
            gl_->screen(frame, layer, r, view.smooth, extra > 0);
            // (Not the top screen's text when it is already shown as subtitles: drawn twice, at two sizes, the HD
            // font's atlas would be rebuilt every frame.)
            if (!(view.subtitles && layer == 0))
                gl_->draw_hd_text(layer, r, layer_extra, layer_extra ? frame_hud.data() : nullptr, layer_extra ? frame_hud_count : 0);
        }
        // Frames per second: the game's frames shown, counted over a second.
        if (count_game_frame) fps_frames_++;
        if (count_game_frame) if (const uint64_t now = SDL_GetTicks(); now - fps_since_ >= 1000) {
            ntr::pad::game_fps10 = int(fps_frames_ * 10000 / (now - fps_since_));
            fps_frames_ = 0;
            fps_since_ = now;
        }
        if (ntr::pad::fps.load()) {  // (the PC menu, F4 and the phone menu all set it)
            char text[16];
            std::snprintf(text, sizeof text, "%d.%d", ntr::pad::game_fps10.load() / 10, ntr::pad::game_fps10.load() % 10);
            // In a corner of the picture (not of the window: on the phone its bars hold the controls).
            ntr::Rect pic = v.top_shown ? v.top : v.bottom;
            if (v.top_shown && v.bottom_shown) {
                const float x1 = std::max(v.top.x + v.top.w, v.bottom.x + v.bottom.w);
                const float y1 = std::max(v.top.y + v.top.h, v.bottom.y + v.bottom.h);
                pic.x = std::min(v.top.x, v.bottom.x), pic.y = std::min(v.top.y, v.bottom.y);
                pic.w = x1 - pic.x, pic.h = y1 - pic.y;
            }
            const float size = 12 * ui, bw = size * float(std::strlen(text)) + 8 * ui, bh = size + 8 * ui;
            const int corner = ntr::pad::fps_corner.load();
            const float bx = (corner & 1) ? pic.x + pic.w - bw - 4 * ui : pic.x + 4 * ui;
            const float by = (corner & 2) ? pic.y + pic.h - bh - 4 * ui : pic.y + 4 * ui;
            gl_->fill({bx, by, bw, bh}, 0xA0000000);
            gl_->text(bx + 4 * ui, by + 4 * ui, size, text, 0xFFFFFFFF);
        }
        if (const std::string pick = ph::temple::picker_text(); !pick.empty()) {  // the lobby's floor picker
            const ntr::Rect pic = v.top_shown ? v.top : v.bottom;
            const float size = 14 * ui, tw = size * float(pick.size());
            const float x = pic.x + std::max(4 * ui, (pic.w - tw) / 2), y = pic.y + 28 * ui;
            gl_->fill({x - 8 * ui, y - 8 * ui, tw + 16 * ui, size + 16 * ui}, 0xC0000000);
            gl_->text(x, y, size, pick, 0xFFFFFFFF);
        }
        if (s_.debug_overlay.load()) {  // Developer: live info, top left of the window, and the wide screen outlined
            const char* const renderers[] = {"Software", "GPU", "Compute"};
            const char* const wides[] = {"", "16:9", "21:9", "16:10"};
            const char* const speeds[] = {"1x", "2x", "4x", "max"};
            char line[160];
            std::vector<std::string> lines;
            std::snprintf(line, sizeof line, "%s %dx  wide %s  layer %s", renderers[!view.gpu ? 0 : view.compute ? 2 : 1],
                          view.gpu ? view.scale : 1, extra > 0 ? wides[std::clamp(view.wide_mode, 1, 3)] : "off",
                          !extra ? "-" : frame.wide_layer == 0 ? "top" : "bottom");
            lines.push_back(line);
            std::snprintf(line, sizeof line, "%d.%d fps  frame %.1f ms  game %.1f ms  speed %s%s", ntr::pad::game_fps10.load() / 10,
                          ntr::pad::game_fps10.load() % 10, debug_total_ms_, debug_game_ms_, speeds[std::clamp(s_.debug_speed.load(), 0, 3)],
                          s_.debug_hold.load() ? "  PAUSED" : "");
            lines.push_back(line);
            lines.push_back(ph::warp::where_text());  // (the game's course and map)
            if (std::string armed = ph::warp::armed_text(); !armed.empty()) lines.push_back(std::move(armed));
            lines.push_back(s_.debug_about);
            const float size = 10 * ui;
            size_t longest = 1;
            for (const std::string& l : lines) longest = std::max(longest, l.size());
            gl_->fill({4 * ui, 4 * ui, size * float(longest) + 8 * ui, (size + 4 * ui) * float(lines.size()) + 6 * ui}, 0xB0000000);
            for (size_t i = 0; i < lines.size(); i++)
                gl_->text(8 * ui, 8 * ui + float(i) * (size + 4 * ui), size, lines[i], 0xFFFFFF80);
            const auto outline = [&](const ntr::Rect& r, uint32_t argb) {
                const float t = 2 * ui;
                gl_->fill({r.x, r.y, r.w, t}, argb);
                gl_->fill({r.x, r.y + r.h - t, r.w, t}, argb);
                gl_->fill({r.x, r.y, t, r.h}, argb);
                gl_->fill({r.x + r.w - t, r.y, t, r.h}, argb);
            };
            // (Outline: the wide screen. With ph-title-flicker merged, both while it holds two-screen 3D, orange when held.)
            if (v.top_shown && extra > 0 && frame.wide_layer == 0) outline(v.top, 0xC000C0FFu);
            if (v.bottom_shown && extra > 0 && frame.wide_layer == 1) outline(v.bottom, 0xC000C0FFu);
        }
        if (const std::string note = s_.current_note(); !note.empty()) {  // "Saved to slot 3"
            const float size = 12 * ui, tw = size * float(note.size());
            const float x = std::max(4 * ui, (float(w) - tw) / 2);
            gl_->fill({x - 8 * ui, float(h) - size - 28 * ui, tw + 16 * ui, size + 16 * ui}, 0xC0000000);
            gl_->text(x, float(h) - size - 20 * ui, size, note, 0xFFFFFFFF);
        }
        s_.achievements.draw_toast(*gl_, w, h, ui, SDL_GetTicks());
#ifndef __ANDROID__
        if (menu_open) {
            // The slots' pictures, read again when a slot changed.
            if (const int version = s_.states_version.load(); version != thumbs_version_) {
                thumbs_version_ = version;
                times_ = slot_times(s_.state_dir);
                resume_time_ = resume_time(s_.state_dir);
                for (int i = 0; i < kSlots; i++) {
                    std::vector<uint32_t> px;
                    int tw = 0, th = 0;
                    if (!times_[size_t(i)].empty() && ntr::read_png(slot_file(s_.state_dir, i + 1, "png").string(), px, tw, th) &&
                        tw == kW && th == kH * 2)
                        gl_->set_thumbnail(i, px.data());
                }
            }
            ntr::Menu menu;
            menu.open = true;
            menu.page = page;
            menu.category = category;
            menu.capture = capture;
            menu.bind_focus = bind_focus;
            menu.selected = selected;
            menu.ach_filter = ach_filter;
            menu.ach_scroll = ach_scroll;
            menu.ach_reset_confirm = ach_reset_confirm;
            ntr::MenuState ms{view.layout, view.gpu, view.scale, view.smooth, view.fps, view.fullscreen, s_.gpu_failed.load(),
                             view.slot, times_};
            ms.fps_corner = view.fps_corner;
            ms.stretch = view.stretch;
            ms.resume_time = resume_time_;
            ms.stick = view.stick;
            ms.wide = view.wide;
            ms.wide_mode = view.wide_mode;
            ms.textures = view.textures;
            ms.fixes = view.fixes;
            ms.interp = view.interp;
            ms.compute = view.compute;
            ms.language = view.language;
            ms.europe = s_.europe;
            ms.hd_text = view.hd_text;
            ms.unpaced = ntr::pad::unpaced.load();
            ms.subtitles = view.subtitles;
            ms.buttons = view.buttons;
            ms.pad_play = view.pad_play;
            ms.pad_mode = view.pad_mode;
            ms.rom_patched = s_.rom_patched;
            {
                std::lock_guard<std::mutex> lock(s_.dev_menu_mutex);
                const ntr::MenuState& d = s_.dev_menu;
                ms.dev = d.dev, ms.test_states = d.test_states, ms.test_state = d.test_state;
                ms.debug_overlay = d.debug_overlay, ms.debug_speed = d.debug_speed, ms.debug_hold = d.debug_hold;
                ms.warp_courses = d.warp_courses, ms.warp_course = d.warp_course, ms.warp_map = d.warp_map;
                ms.warp_entrance = d.warp_entrance, ms.warp_armed = d.warp_armed;
            }
            if (page == 2) ms.achievements = s_.achievements.snapshot();
            const int layer = view.layout == Layout::Top ? 0 : 1;  // the screen the player looks at
            menu.draw(*gl_, ms, float(w), float(h), ui, float(ntr::pad::game_fps10.load()) / 10.0f,
                      [&](int slot, const ntr::Rect& r) { gl_->thumbnail(slot, layer, r); });
        }
#else
        (void)menu_open;
#endif
        gl_->end();
    }

    // Runs at the DS's 59.83 frames a second (unless unpaced, by --unpaced or the menu's developer option, or
    // fast-forwarding).
    void pace() {
        using clock = std::chrono::steady_clock;
        const auto now = clock::now();
        // This frame's work (emulating and drawing) ran from the end of the last wait until now: tell Android, so it
        // keeps the cores fast enough for the deadline (perf_hint.hpp). Not during fast-forward or a pause.
        perf_hint_.start(int64_t(kFrameSeconds * 1e9));
        if (work_start_.time_since_epoch().count() != 0 && !s_.paused.load() && !s_.fast_forward.load())
            perf_hint_.report(std::chrono::duration_cast<std::chrono::nanoseconds>(now - work_start_).count());
        if (unpaced_ || ntr::pad::unpaced.load() || s_.fast_forward.load() || s_.debug_speed.load() == 3) {
            next_ = now;
            work_start_ = clock::now();
            perf_end_ = {};
            return;
        }
        const int speed = s_.debug_speed.load() == 2 ? 4 : s_.debug_speed.load() == 1 ? 2 : 1;  // (developer: 2x, 4x)
        const auto period = std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(kFrameSeconds / speed));
        if (next_.time_since_epoch().count() == 0 || now - next_ > std::chrono::milliseconds(100)) next_ = now;
        next_ += period;
        const bool late = next_ <= now;
        if (next_ > now) SDL_DelayPrecise(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(next_ - now).count()));
        work_start_ = clock::now();
        // The frame timing log: this frame from the end of the last one's wait to the end of its own.
        if (perf_end_.time_since_epoch().count() != 0 && !s_.paused.load()) {
            perf_.wait = late ? 0.0 : std::chrono::duration<double, std::milli>(work_start_ - now).count();
            perf_.total = std::chrono::duration<double, std::milli>(work_start_ - perf_end_).count();
            perf_.late = late;
            ntr::perf::frame(perf_);
            debug_total_ms_ = perf_.total, debug_game_ms_ = perf_.game;
        }
        perf_end_ = work_start_;
        // Developer pause (F10) and frame advance (F7): the game thread waits here, between frames.
        if (s_.debug_hold.load()) {
            while (s_.debug_hold.load() && !s_.debug_step.exchange(false) && !s_.quit.load()) SDL_Delay(5);
            next_ = {}, perf_end_ = {};  // (the time paused is not a slow frame)
        }
    }

    ntr::perf::Frame perf_;  // this frame's times so far (the frame timing log)
    double debug_total_ms_ = 0, debug_game_ms_ = 0;  // the last paced frame's times (the debug overlay)
    bool perf_cutscene_ = false;
    std::string perf_renderer_;  // (the context last given to the log)
    bool perf_context_cutscene_ = false;
    std::chrono::steady_clock::time_point perf_end_{};  // when the last frame's wait ended

    ntr::PerfHint perf_hint_;
    std::chrono::steady_clock::time_point work_start_{};  // when this frame's work began (the end of the last wait)

    Shared& s_;
    SDL_Window* window_;  // (the window the game thread draws to)
    SDL_AudioStream* audio_;
    std::vector<ScriptStep> script_;
    uint64_t exit_after_;
    uint64_t bench_start_ns_ = 0;
    std::string test_name_;  // the developer test state loading (kTestSlot)
    bool unpaced_;
    ntr::Runtime* rt_ = nullptr;
    ntr::Frame last_{};  // (a copy: the runtime's goes when on_frame returns)
    bool have_last_ = false;
    int save_slot_ = 0, load_slot_ = 0;  // a save or load under way
    bool continue_ = false, resume_ = false;  // (set_resume)
    int start_slot_ = 0;                     // (set_start_slot)
    bool resume_cleared_ = false;  // the resume state was deleted as older than a cartridge save
    bool resume_pending_ = false;  // the resume state was asked for while another state was being saved
    std::vector<uint32_t> thumb_;        // the picture of the state being saved
    uint64_t frames_ = 0;
    uint64_t video_asked_ = 0;  // the frame of the last renderer change asked for
    uint64_t fps_since_ = 0, fps_frames_ = 0;  // (the FPS counter)
    std::chrono::steady_clock::time_point next_{};
    ntr::GlPresenter* gl_ = nullptr;  // (null: the phone's fallback, the main thread draws)
    ph::Stick stick_;
    ph::actions::Layout play_;    // Button actions (ph_actions.hpp)
    ph::actions::Pointer pointer_;  // ... and its pointer on the game's screens
    bool last_blow_ = false;        // (the debug log's blow on / off)
#ifndef __ANDROID__
    int thumbs_version_ = -1;  // the slot pictures in gl_ (states_version)
    std::array<std::string, kSlots> times_{};
    std::string resume_time_;  // when the resume state was written ("" none)
#endif
};

// Everything the game thread needs to create and run the game.
struct GameThreadArgs {
    Shared* shared;
    SDL_Window* window;
    Host* host;
    std::vector<uint8_t> rom;
    ntr::GameCode code;
    ntr::RuntimeOptions options;
};

int SDLCALL game_thread(void* p) {
    auto* a = static_cast<GameThreadArgs*>(p);
    // The display's OpenGL context lives on this thread: the runtime's GPU renderer draws with it here.
    ntr::GlPresenter gl;
    std::string error;
    const bool have_gl = gl.init(a->window, error);
    if (have_gl) {
        std::fprintf(stderr, "video: OpenGL %s%s\n", gl.version().c_str(), gl.gpu_ok() ? "" : " (no GPU renderer)");
        ntr::log::set_gpu("OpenGL " + gl.version() + (gl.gpu_ok() ? "" : " (no GPU renderer)"));
        a->host->set_gl(&gl);
        if (!gl.gpu_ok()) a->options.video = ntr::VideoSettings{}, a->shared->gpu_failed = true;
        a->shared->gl_display = 1;
    } else {
#ifdef __ANDROID__
        // The main thread draws the software renderer's frames with SDL's renderer instead.
        std::fprintf(stderr, "video: %s: the phone's fallback display, software renderer\n", error.c_str());
        ntr::log::set_gpu("no OpenGL ES 3: " + error);
        a->options.video = ntr::VideoSettings{};
        a->shared->gpu_failed = true;
        a->shared->gl_display = -1;
#else
        a->shared->start_error = "Cannot start OpenGL 3.3: " + error;
        a->shared->started = -1;
        a->shared->game_done = true;
        return 0;
#endif
    }
    {
        std::unique_ptr<ntr::Runtime> rt = ntr::Runtime::create(std::move(a->rom), a->code, *a->host, std::move(a->options));
        a->host->attach(rt.get());
        a->shared->started = 1;
        a->shared->exit_code = rt->run();
        // (rt is destroyed here, on this thread: the GPU renderer's resources need the context)
    }
    if (have_gl) {
        ntr::second::release();
        gl.shutdown();
    }
    a->shared->game_done = true;
    return 0;
}

// The keyboard and gamepad through the player's button map (the menu's Buttons category; button_map.hpp). The
// numbers it keeps are SDL's own:
static_assert(ntr::kPadSouth == SDL_GAMEPAD_BUTTON_SOUTH && ntr::kPadEast == SDL_GAMEPAD_BUTTON_EAST &&
              ntr::kPadWest == SDL_GAMEPAD_BUTTON_WEST && ntr::kPadNorth == SDL_GAMEPAD_BUTTON_NORTH &&
              ntr::kPadBack == SDL_GAMEPAD_BUTTON_BACK && ntr::kPadGuide == SDL_GAMEPAD_BUTTON_GUIDE &&
              ntr::kPadStart == SDL_GAMEPAD_BUTTON_START && ntr::kPadLeftStick == SDL_GAMEPAD_BUTTON_LEFT_STICK &&
              ntr::kPadRightStick == SDL_GAMEPAD_BUTTON_RIGHT_STICK &&
              ntr::kPadLeftShoulder == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER &&
              ntr::kPadRightShoulder == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER &&
              ntr::kPadUp == SDL_GAMEPAD_BUTTON_DPAD_UP && ntr::kPadDown == SDL_GAMEPAD_BUTTON_DPAD_DOWN &&
              ntr::kPadLeft == SDL_GAMEPAD_BUTTON_DPAD_LEFT && ntr::kPadRight == SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
static_assert(SDL_SCANCODE_X == 27 && SDL_SCANCODE_Z == 29 && SDL_SCANCODE_RSHIFT == 229 && SDL_SCANCODE_BACKSPACE == 42);

uint32_t keyboard_buttons(const ntr::ButtonMap& m) {
    const bool* k = SDL_GetKeyboardState(nullptr);
    uint32_t b = 0;
    for (int i = 0; i < ntr::kDsButtons; i++)
        if (const int sc = m.key[size_t(i)]; sc > 0 && sc < SDL_SCANCODE_COUNT && k[sc]) b |= ntr::ds_bit(i);
    if (m.select_key2 > 0 && m.select_key2 < SDL_SCANCODE_COUNT && k[m.select_key2]) b |= ntr::KeySelect;
    return b;
}

uint32_t key_bit(const ntr::ButtonMap& m, SDL_Scancode sc) { return ntr::key_bits(m, int(sc)); }

// Gamepad: by position by default (the DS's A is the right face button, as on a Nintendo pad), else as remapped.
uint32_t pad_button_bit(const ntr::ButtonMap& m, int button) { return ntr::pad_bits(m, button); }

// `stick`: the left stick is the analog stick (ph_stick.hpp), not the D-pad.
uint32_t gamepad_buttons(SDL_Gamepad* pad, bool stick, const ntr::ButtonMap& m) {
    if (!pad) return 0;
    uint32_t b = 0;
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
        if (SDL_GetGamepadButton(pad, SDL_GamepadButton(i))) b |= pad_button_bit(m, i);
    if (stick) return b;
    const float x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
    const float y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
    if (std::hypot(x, y) > 0.35f) {  // the nearest of eight directions
        const float d = 0.38268343f * std::hypot(x, y);  // sin(22.5 degrees)
        if (x < -d) b |= ntr::KeyLeft;
        if (x > d) b |= ntr::KeyRight;
        if (y < -d) b |= ntr::KeyUp;
        if (y > d) b |= ntr::KeyDown;
    }
    return b;
}

void error_box(const std::string& text, SDL_Window* window = nullptr) {
    std::fprintf(stderr, "%s\n", text.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kTitle, text.c_str(), window);
}

#ifndef __ANDROID__
// The renderer chosen, in short, for a bug report ("GPU 4x").
std::string renderer_text(const Settings& s) {
    const char* const renderers[] = {"Software", "GPU", "Compute"};
    return std::string(renderers[!s.gpu ? 0 : s.compute ? 2 : 1]) + " " + std::to_string(s.gpu ? s.scale : 1) + "x";
}
#endif

#ifdef PH_PC_SETUP
// ---- first-run setup (PC): the player's ROM → ph_game.dll in the data folder, built here (game_builder.cpp) ----

// The system's open-file dialog; "" when cancelled.
fs::path pick_rom_file() {
#ifdef _WIN32
    std::string error;
    const std::string picked = ntr::win_pick_rom(error);
    if (!error.empty()) error_box(error);
    return picked.empty() ? fs::path() : fs::u8path(picked);
#else
    struct Pick {
        std::atomic<int> done{0};
        std::string path;
    } pick;
    static const SDL_DialogFileFilter filters[] = {{"Nintendo DS ROM", "nds"}, {"All files", "*"}};
    SDL_ShowOpenFileDialog(
        [](void* user, const char* const* files, int) {
            auto* p = static_cast<Pick*>(user);
            if (files && files[0]) p->path = files[0];
            p->done = 1;
        },
        &pick, nullptr, filters, 2, nullptr, false);
    while (!pick.done) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {}
        SDL_Delay(15);
    }
    return pick.path.empty() ? fs::path() : fs::u8path(pick.path);
#endif
}

// The ROM kept in the data folder after setup: rom/azee.nds (USA) or rom/azep.nds (Europe); "" when none.
fs::path kept_rom(const fs::path& data_dir) {
    std::error_code ec;
    for (const char* name : {"azee.nds", "azep.nds"})
        if (fs::exists(data_dir / "rom" / name, ec)) return data_dir / "rom" / name;
    return {};
}

bool build_module(const fs::path& data_dir, const fs::path& rom_path, const fs::path& module);

// ---- Migrate: save states made with another ROM of this game (a patched or clean dump) ----
// A state loads only with the ROM it was made with (its cart id: the header's game code, its CRC above;
// savestate.cpp). The ROM replaced by Change ROM is kept in rom\previous\ (named by SHA-1) for that.

// The cart id the save states of this ROM carry; 0 when it cannot be read.
uint32_t rom_state_id(const fs::path& rom) {
    std::ifstream f(rom, std::ios::binary);
    uint8_t h[0x160] = {};
    if (!f.read(reinterpret_cast<char*>(h), sizeof h)) return 0;
    uint32_t code = 0;
    std::memcpy(&code, h + 0x0C, 4);
    return code ^ (uint32_t(h[0x15E] | (h[0x15F] << 8)) << 16);
}

// The ROM's game code ("AZEE"), "" when it cannot be read.
std::string rom_game_code(const fs::path& rom) {
    std::ifstream f(rom, std::ios::binary);
    char h[16] = {};
    if (!f.read(h, sizeof h)) return {};
    return std::string(h + 12, 4);
}

// The cart id in a save state file's header (magic "NTRS", version, id), 0 when it is not a state.
uint32_t state_file_id(const fs::path& state) {
    std::ifstream f(state, std::ios::binary);
    uint8_t h[12] = {};
    if (!f.read(reinterpret_cast<char*>(h), sizeof h)) return 0;
    uint32_t magic = 0, id = 0;
    std::memcpy(&magic, h, 4);
    std::memcpy(&id, h + 8, 4);
    return magic == 0x5354524Eu ? id : 0;
}

struct ForeignState {
    int slot = 0;
    uint32_t id = 0;
    std::string when;
};

// The save state slots made with another ROM of this game than `current` (the low half of the id: the same game
// code start), newest first.
std::vector<ForeignState> foreign_states(const fs::path& data_dir, uint32_t current) {
    std::vector<std::pair<fs::file_time_type, ForeignState>> found;
    std::error_code ec;
    const fs::path dir = data_dir / "states";
    for (int slot = 1; current && slot <= kSlots; slot++) {
        const fs::path state = slot_file(dir, slot, "state");
        const uint32_t id = state_file_id(state);
        if (!id || id == current || ((id ^ current) & 0xFFFFu) != 0) continue;
        std::string when;
        if (std::ifstream t(slot_file(dir, slot, "txt")); t) std::getline(t, when);
        found.push_back({fs::last_write_time(state, ec), {slot, id, when.empty() ? "saved" : when}});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<ForeignState> out;
    for (const auto& f : found) out.push_back(f.second);
    return out;
}

// Keeps a copy of `rom` in rom\previous\ (unless its SHA-1 is `skip_sha1`: the ROM replacing it).
void keep_previous_rom(const fs::path& data_dir, const fs::path& rom, const std::string& skip_sha1) {
    std::error_code ec;
    const std::vector<uint8_t> bytes = read_file(rom);
    if (bytes.empty()) return;
    const std::string sha = ntr::to_hex(ntr::sha1(bytes));
    if (sha == skip_sha1) return;
    const fs::path dir = data_dir / "rom" / "previous";
    fs::create_directories(dir, ec);
    if (!fs::exists(dir / (sha + ".nds"), ec)) fs::copy_file(rom, dir / (sha + ".nds"), ec);
}

// The kept previous ROM whose save states carry `id`, or none.
fs::path previous_rom_for(const fs::path& data_dir, uint32_t id) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(data_dir / "rom" / "previous", ec))
        if (e.path().extension() == ".nds" && rom_state_id(e.path()) == id) return e.path();
    return {};
}

// Asks for the ROM (until a supported one or Quit), keeps a copy in the data folder, builds the game with a progress
// window. Returns false when the player quits or the build fails (after saying why).
bool first_run_setup(const fs::path& data_dir, fs::path& rom_path, const fs::path& module) {
    std::error_code ec;
    for (;;) {
        if (!rom_path.empty() && fs::exists(rom_path, ec)) {
            const std::vector<uint8_t> rom = read_file(rom_path);
            const ntr::KnownRom* known = ntr::find_known_rom(ntr::sha1(rom));
            if (known && known->supported && ph::select_release(known->game_code)) {
                std::string lower_code = known->game_code;
                for (char& ch : lower_code)
                    if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
                const fs::path kept = data_dir / "rom" / (lower_code + ".nds");
                if (rom_path != kept) {
                    fs::create_directories(kept.parent_path(), ec);
                    // (the ROM it replaces: kept in rom\previous\, so states made with it can be migrated)
                    const std::string new_sha1 = ntr::to_hex(ntr::sha1(rom));
                    if (const fs::path old = kept_rom(data_dir); !old.empty()) keep_previous_rom(data_dir, old, new_sha1);
                    for (const char* name : {"azee.nds", "azep.nds"})  // (one kept ROM: a new region replaces the old)
                        fs::remove(data_dir / "rom" / name, ec);
                    std::ofstream(kept, std::ios::binary).write(reinterpret_cast<const char*>(rom.data()),
                                                                std::streamsize(rom.size()));
                    rom_path = kept;
                }
                break;
            }
            error_box(rom_path.string() + " is not a supported Phantom Hourglass dump (USA or Europe, clean or "
                      "patched).\nSHA-1 " + ntr::to_hex(ntr::sha1(rom)));
        }
        const SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Select ROM..."},
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit"}};
        const SDL_MessageBoxData box = {SDL_MESSAGEBOX_INFORMATION, nullptr, kTitle,
            "Welcome! Select your own Phantom Hourglass dump: USA or Europe, the clean ROM or the D-pad / button "
            "controls patch.\n\nThe game is then built on this PC from it, once (about a minute). Nothing is downloaded.",
            2, buttons, nullptr};
        int choice = 0;
        if (!SDL_ShowMessageBox(&box, &choice) || choice != 1) return false;
        rom_path = pick_rom_file();
        if (rom_path.empty()) continue;
    }

    return build_module(data_dir, rom_path, module);
}

// Builds the game from `rom_path` into `module`, with a small progress window; the work files go under `data_dir`
// (build-tools\, build-work\, opt\: removed afterwards). False after saying why when it fails.
bool build_module(const fs::path& data_dir, const fs::path& rom_path, const fs::path& module) {
    // ---- build, with a small progress window ----
    SDL_Window* window = SDL_CreateWindow(kTitle, 520, 120, 0);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    std::atomic<int> progress{0};
    std::atomic<bool> finished{false}, clang_phase{false};
    std::string error;
    std::thread worker([&] {
        const auto u8 = [](const fs::path& p) { const auto s = p.u8string(); return std::string(s.begin(), s.end()); };
        // The compiler's files travel inside the exe: unpack them next to the work folder, remove them afterwards.
        const fs::path tools = data_dir / "build-tools";
        error = ntr::unpack_toolchain(u8(tools));
#ifdef PH_PC_CLANG
        // clang first (pc_optimizer.cpp): recompile to C, then clang -O2 compiles it; TinyCC only when that fails.
        if (error.empty()) {
            const fs::path opt = ntr::pc_opt_dir(data_dir);
            std::error_code opt_ec;
            std::atomic<int> step{0};
            std::string clang_error = ntr::build_game(u8(rom_path), u8(tools), u8(module), u8(data_dir / "build-work"),
                                                     step, u8(opt / "gen"), false);
            if (clang_error.empty()) {
                fs::rename(tools / "tcc" / "include", opt / "inc", opt_ec);
                if (!opt_ec) fs::rename(tools / "rt", opt / "rt", opt_ec);
                if (opt_ec) clang_error = "cannot keep the compiler's headers: " + opt_ec.message();
            }
            if (clang_error.empty()) {
                clang_phase = true;
                clang_error = ntr::pc_clang_build(data_dir, module, progress);
            }
            fs::remove_all(opt, opt_ec);
            if (!clang_error.empty()) {  // (TinyCC: a working, slower game)
                std::fprintf(stderr, "setup: clang failed, TinyCC instead: %s\n", clang_error.c_str());
                clang_phase = false;
                error = ntr::build_game(u8(rom_path), u8(tools), u8(module), u8(data_dir / "build-work"), progress);
            }
        }
#else
        if (error.empty())
            error = ntr::build_game(u8(rom_path), u8(tools), u8(module), u8(data_dir / "build-work"), progress);
#endif
        std::error_code rm_ec;
        fs::remove_all(tools, rm_ec);
        finished = true;
    });
    const uint64_t start = SDL_GetTicks();
    while (!finished) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {}  // (closing the window waits for the build: TinyCC can't be stopped midway)
        const int p = progress;
        if (window) {
            const uint64_t s = (SDL_GetTicks() - start) / 1000;
            char clock[16];
            std::snprintf(clock, sizeof clock, " (%u:%02u)", unsigned(s / 60), unsigned(s % 60));
            const std::string title = std::string(clang_phase ? "Compiling the game with clang (best speed, once)... "
                                                  : p < 20 ? "Recompiling your ROM... " : "Building the game... ") +
                                      std::to_string(p) + "%" + clock;
            SDL_SetWindowTitle(window, title.c_str());
        }
        if (renderer) {
            SDL_SetRenderDrawColor(renderer, 24, 26, 30, 255);
            SDL_RenderClear(renderer);
            const SDL_FRect back = {20, 50, 480, 20}, bar = {20, 50, 480.0f * float(p) / 100.0f, 20};
            SDL_SetRenderDrawColor(renderer, 60, 64, 72, 255);
            SDL_RenderFillRect(renderer, &back);
            SDL_SetRenderDrawColor(renderer, 47, 158, 110, 255);
            SDL_RenderFillRect(renderer, &bar);
            SDL_RenderPresent(renderer);
        }
        SDL_Delay(30);
    }
    worker.join();
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    if (!error.empty()) {
        error_box("The game could not be built:\n" + error);
        return false;
    }
    std::fprintf(stderr, "setup: game built in %.1f s\n", double(SDL_GetTicks() - start) / 1000.0);
    return true;
}

// ---- the launcher (PC): Continue / Start game, Change ROM, Rebuild game, Open data folder and the main settings ----

// Whether `path` is a Phantom Hourglass dump this program can build; else `why` says what it is.
bool supported_rom(const fs::path& path, std::string& why) {
    const std::vector<uint8_t> rom = read_file(path);
    if (rom.empty()) return why = "Cannot read " + path.string(), false;
    const ntr::KnownRom* known = ntr::find_known_rom(ntr::sha1(rom));
    if (known && known->supported && ph::select_release(known->game_code)) return true;
    why = path.string() + " is not a supported Phantom Hourglass dump (USA or Europe, clean or patched).\nSHA-1 " +
          ntr::to_hex(ntr::sha1(rom));
    return false;
}

// "Report a bug" in the launcher (before the game starts): the ROM kept, if there is one, and the settings.
void launcher_bug_report(const fs::path& data_dir, const fs::path& rom, const Settings& s) {
    ntr::BugReportInfo info{data_dir, "none", "(no ROM yet)", "-", renderer_text(s)};
    if (!rom.empty()) {
        const std::vector<uint8_t> bytes = read_file(rom);
        const ntr::Sha1Digest digest = ntr::sha1(bytes);
        const ntr::KnownRom* k = ntr::find_known_rom(digest);
        info.rom_sha1 = ntr::to_hex(digest);
        info.rom_code = k ? k->game_code
                          : bytes.size() >= 16 ? std::string(reinterpret_cast<const char*>(&bytes[12]), 4) : "?";
        info.rom_release = k ? k->description : "(not a known dump)";
    }
    std::string error;
    const fs::path report = ntr::write_bug_report(info, error);
    if (!report.empty()) ntr::open_bug_report(report, info, error);
    if (!error.empty()) error_box(error);
}

void info_box(const std::string& text) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, kTitle, text.c_str(), nullptr);
}

// Migrate: a save state made with another ROM of this game opens with that ROM (kept in rom\previous\, else the player
// selects it), built beside the game in migrate\. The player saves in the game, and the in-game save (the same for
// every dump of a release) then plays with the current ROM. `slot` 0: the player picks one (`ask`: the launcher; else
// --migrate, which only uses a kept ROM). True when `m` is ready to run.
bool prepare_migration(const fs::path& data_dir, const fs::path& current_rom, int slot, bool ask, Migration& m) {
    const uint32_t current = rom_state_id(current_rom);
    const std::string code = rom_game_code(current_rom);
    const std::vector<ForeignState> states = foreign_states(data_dir, current);
    if (states.empty()) {
        const std::string none = "There are no save states here made with another ROM of Phantom Hourglass.";
        if (ask) info_box(none);
        else error_box(none);
        return false;
    }
    const ForeignState* pick = nullptr;
    if (slot) {
        for (const ForeignState& f : states)
            if (f.slot == slot) pick = &f;
        if (!pick) return error_box("Slot " + std::to_string(slot) + " was not made with another ROM of this game."), false;
    } else {
        const size_t n = std::min<size_t>(states.size(), 6);
        std::vector<std::string> labels;
        for (size_t i = 0; i < n; i++) labels.push_back("Slot " + std::to_string(states[i].slot) + " (" + states[i].when + ")");
        std::vector<SDL_MessageBoxButtonData> buttons;
        for (size_t i = 0; i < n; i++)
            buttons.push_back({i == 0 ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0u, int(i) + 1, labels[i].c_str()});
        buttons.push_back({SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"});
        const std::string text = std::to_string(states.size()) +
            " save state(s) here were made with another ROM of Phantom Hourglass (a patched or clean dump), so they "
            "don't load with yours.\n\nPick one: the game opens there with that ROM. Save in the game (Menu, Save), "
            "then close the game. Your progress is then in your save file, and it plays with your current ROM.";
        const SDL_MessageBoxData box = {SDL_MESSAGEBOX_INFORMATION, nullptr, kTitle, text.c_str(), int(buttons.size()),
                                        buttons.data(), nullptr};
        int choice = 0;
        if (!SDL_ShowMessageBox(&box, &choice) || choice <= 0) return false;
        pick = &states[size_t(choice - 1)];
    }
    const std::string slot_name = "slot " + std::to_string(pick->slot);
    fs::path rom = previous_rom_for(data_dir, pick->id);
    if (rom.empty()) {
        if (!ask) return error_box("No kept ROM (rom\\previous\\) matches " + slot_name + "."), false;
        info_box("Select the ROM " + slot_name + " was made with (for example your D-pad patched dump). A copy is kept for next time.");
        const fs::path picked = pick_rom_file();
        if (picked.empty()) return false;
        std::string why;
        if (!supported_rom(picked, why)) return error_box(why), false;
        if (rom_state_id(picked) != pick->id)
            return error_box(picked.string() + " is not the ROM " + slot_name + " was made with."), false;
        keep_previous_rom(data_dir, picked, "");
        rom = previous_rom_for(data_dir, pick->id);
        if (rom.empty()) rom = picked;
    }
    if (rom_game_code(rom) != code)
        return error_box(slot_name + " is from another region (" + rom_game_code(rom) + ", your ROM is " + code +
                         "): its save would not be yours."), false;
    const fs::path dir = data_dir / "migrate", module = dir / "game" / ntr::default_module_path().filename();
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(module.parent_path(), ec);
    if (!build_module(dir, rom, module)) return false;
    m.slot = pick->slot, m.rom = rom, m.module = module;
    if (ask)
        info_box("The game now opens at " + slot_name + " with that ROM. Save in the game (Menu, Save), then close "
                 "the game: your save file then has that progress, for your current ROM.");
    return true;
}

std::string mib(uintmax_t bytes) { return std::to_string((bytes + (1u << 19)) >> 20) + " MB"; }

std::string u8_string(const fs::path& p) {
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

// 0: quit, 1: start the game, 2: continue from the resume state, 3: Migrate (`migration`). `rom_path` becomes the ROM the game was built from
// when the player builds again here; game/ph_game.id is written after each build (removed when one fails, so the
// next start builds again). Saves, save states and settings stay.
int run_launcher(const fs::path& data_dir, fs::path& rom_path, const fs::path& module, const fs::path& id_path,
                 const std::string& exe_id, Migration& migration) {
    const fs::path settings_path = data_dir / "settings.ini";
    Settings s = load_settings(settings_path);
    ntr::launcher::Window win(kTitle, ph::kHdFontData, ph::kHdFontSize);
    if (!win.ok()) return 1;  // (no window for it: straight into the game, as before)
    const auto build = [&](fs::path rom) {
        std::error_code ec;
        win.hide();
        if (first_run_setup(data_dir, rom, module)) {
            rom_path = rom;
            if (!exe_id.empty()) std::ofstream(id_path) << exe_id << '\n';
        } else {
            fs::remove(id_path, ec);
        }
        win.show();
    };
    for (;;) {
        std::error_code ec;
        ntr::launcher::View v;
        v.app_name = "Phantom Hourglass Recomp";
        v.short_name = "PH";
        v.series = "THE LEGEND OF ZELDA";
        v.title = "Phantom Hourglass";
#ifdef PH_BUILD_LABEL
        v.version = PH_BUILD_LABEL;
#endif
        v.art = 0;  // (the sea)
        v.accent = 0xF5A524;
        const fs::path rom = rom_path.empty() ? kept_rom(data_dir) : rom_path;
        const std::string name = u8_string(rom.filename());
        if (!rom.empty())
            v.rom_line = name + (name == "azep.nds" ? " (Europe), " : name == "azee.nds" ? " (USA), " : ", ") +
                         mib(fs::file_size(rom, ec));
        std::string built_id;
        if (std::ifstream f(id_path); f) std::getline(f, built_id);
        v.can_play = fs::exists(module, ec) && (exe_id.empty() || built_id == exe_id);
        v.game_line = v.can_play ? "Built for this version, " + mib(fs::file_size(module, ec))
                                 : "Not built for this version yet: Rebuild game";
        v.data_dir = u8_string(data_dir);
        v.resume_time = resume_time(data_dir / "states");
        if (const size_t n = rom.empty() ? 0 : foreign_states(data_dir, rom_state_id(rom)).size(); n) {
            v.can_migrate = true;
            v.migrate_line = std::to_string(n) + (n == 1 ? " state" : " states") +
                             " made with another ROM (for example a patched one): open one with it, save in the game";
        }
        const bool gl = s.gpu && !s.compute;  // (texture filtering: the OpenGL renderer only)
        constexpr int kWideModes[] = {0, 3, 1, 2};  // the Widescreen row: 4:3 (off), 16:10, 16:9, 21:9
        int wide = 0;
        for (int i = 1; i < 4; i++)
            if (s.wide && s.gpu && kWideModes[i] == s.wide_mode) wide = i;
        int res = 1;
        for (int i = 0; i < 4; i++)
            if (kScales[i] == s.scale) res = i;
        v.options = {
            {"Screen", {"Touch", "Top", "Both"}, int(s.layout), {true, true, true}},
            {"Renderer", {"Software", "GPU", "Compute"}, !s.gpu ? 0 : s.compute ? 2 : 1, {true, true, true}},
            {"Resolution", {"2x", "4x", "6x", "8x"}, res, {s.gpu, s.gpu, s.gpu, s.gpu}},
            {"3D textures", {"Pixels", "Smooth", "Sharp", "xBR"}, gl ? s.textures : 0, {true, gl, gl, gl}},
            {"Widescreen", {"4:3", "16:10", "16:9", "21:9"}, wide, {true, s.gpu, s.gpu, s.gpu}},
            // 3D at 60 fps by blending the game's 30 fps 3D (a test: off until tried; one frame more latency).
            {"3D frame rate (test)", {"30 fps", "60 fps"}, s.interp ? 1 : 0, {true, true}},
            {"Fullscreen", {"Off", "On"}, s.fullscreen ? 1 : 0, {true, true}},
            {"HD text", {"Off", "On"}, s.hd_text ? 1 : 0, {true, true}},
            // Developer option, for testing only (gameplay bugs may happen; not saved): no 60 fps limit, no sound.
            {"Developer (testing only)", {"60 fps", "Unpaced"}, ntr::pad::unpaced.load() ? 1 : 0, {true, true}},
            // Developer option: the frame timing log in log.txt, with each slow frame (for slowdown reports).
            {"Performance log (developer)", {"Off", "On"}, s.perf_log ? 1 : 0, {true, true}},
            // Developer mode, for testers (may cause gameplay bugs): the menu's Dev rows (Jump to, debug overlay,
            // game speed, debug save / load, Warp to), as --dev or dev=1 do. Off by default; asks the first time.
            {"Developer mode (testing only)", {"Off", "On"}, s.dev ? 1 : 0, {true, true}},
        };
        switch (win.run(v)) {
            case ntr::launcher::Action::Quit: return 0;
            case ntr::launcher::Action::Play: return 1;
            case ntr::launcher::Action::Continue: return 2;
            case ntr::launcher::Action::Rebuild: {
                const fs::path from = kept_rom(data_dir);
                build(from.empty() ? rom_path : from);  // (none at all: the setup asks for one)
                break;
            }
            case ntr::launcher::Action::ChangeRom: {
                const fs::path picked = pick_rom_file();
                std::string why;
                if (picked.empty()) break;
                if (!supported_rom(picked, why)) {
                    error_box(why);
                    break;
                }
                build(picked);
                break;
            }
            case ntr::launcher::Action::OpenFolder: {
                fs::create_directories(data_dir, ec);
                const auto u8 = fs::absolute(data_dir, ec).generic_u8string();
                const std::string url = "file:///" + std::string(u8.begin(), u8.end());
                if (!SDL_OpenURL(url.c_str())) error_box("Cannot open " + url + ": " + SDL_GetError());
                break;
            }
            case ntr::launcher::Action::ReportBug: launcher_bug_report(data_dir, rom, s); break;
            case ntr::launcher::Action::Migrate:
                win.hide();
                if (prepare_migration(data_dir, rom, 0, true, migration)) return 3;
                win.show();
                break;
            case ntr::launcher::Action::Changed: {
                const int c = v.options[size_t(win.changed_option)].chosen;
                switch (win.changed_option) {
                    case 0: s.layout = Layout(c); break;
                    case 1: s.gpu = c >= 1, s.compute = c == 2; break;
                    case 2: s.scale = kScales[c]; break;
                    case 3: s.textures = c; break;
                    case 4:
                        s.wide = c != 0;
                        if (c) s.wide_mode = kWideModes[c];
                        break;
                    case 5: s.interp = c == 1; break;
                    case 6: s.fullscreen = c == 1; break;
                    case 7: s.hd_text = c == 1; break;
                    case 8: ntr::pad::unpaced = c == 1; break;  // (not saved: the next start is paced)
                    case 9: s.perf_log = c == 1; break;
                    case 10:
                        if (c == 1 && !s.dev_ok) {
                            const SDL_MessageBoxButtonData buttons[] = {
                                {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"},
                                {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Turn on"}};
                            const SDL_MessageBoxData box = {SDL_MESSAGEBOX_WARNING, nullptr, kTitle,
                                "Developer mode is for testing only and may cause gameplay bugs.\n\nIt adds a Dev "
                                "category to the in-game menu: Jump to test states, Warp to, Debug overlay, Game speed, "
                                "debug save / load and pause (F10 / F7). Jumping or warping can put your game in a "
                                "state it never reaches normally: keep a save from before.\n\nTurn it on?",
                                2, buttons, nullptr};
                            int choice = 0;
                            if (!SDL_ShowMessageBox(&box, &choice) || choice != 1) break;  // (stays off)
                            s.dev_ok = true;
                        }
                        s.dev = c == 1;
                        break;
                    default: break;
                }
                save_settings(settings_path, s);
                break;
            }
            default: break;
        }
    }
}
#endif

}  // namespace

#ifdef __ANDROID__
// ---- Android: the in-game menu's Dev rows (PhMenu.java, shown with the launcher's Developer mode) -----------------
// The PC menu's developer rows done from Java: test states, warp, the debug overlay, game speed, pause, debug state.
// They act on the running game's Shared (set while main runs).
namespace {
std::atomic<Shared*> g_dev_shared{nullptr};
std::mutex g_dev_mutex;
fs::path g_dev_data_dir;
std::vector<TestState> g_dev_test_states;  // as last listed (nativeDevTestStates), for nativeDevLoadTestState

jobjectArray dev_strings(JNIEnv* env, const std::vector<std::string>& v) {
    jobjectArray out = env->NewObjectArray(jsize(v.size()), env->FindClass("java/lang/String"), nullptr);
    for (size_t i = 0; i < v.size(); i++) {
        jstring s = env->NewStringUTF(v[i].c_str());
        env->SetObjectArrayElement(out, jsize(i), s);
        env->DeleteLocalRef(s);
    }
    return out;
}
}  // namespace

extern "C" JNIEXPORT jobjectArray JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevTestStates)(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(g_dev_mutex);
    g_dev_test_states = g_dev_data_dir.empty() ? std::vector<TestState>{} : list_test_states(g_dev_data_dir);
    std::vector<std::string> labels;
    for (const TestState& t : g_dev_test_states) labels.push_back(t.label);
    return dev_strings(env, labels);
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevLoadTestState)(JNIEnv*, jclass, jint index) {
    Shared* s = g_dev_shared.load();
    std::lock_guard<std::mutex> lock(g_dev_mutex);
    if (!s || index < 0 || size_t(index) >= g_dev_test_states.size()) return;
    std::lock_guard<std::mutex> lock2(s->test_state_mutex);
    s->test_state_load = g_dev_test_states[size_t(index)].file;
}

extern "C" JNIEXPORT jobjectArray JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevWarpCourses)(JNIEnv* env, jclass) {
    std::vector<std::string> labels;
    for (int c = 0; c < ph::warp::kCourseCount; c++) labels.push_back(ph::warp::course_label(c));
    return dev_strings(env, labels);
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevWarpArm)(JNIEnv*, jclass, jint course, jint map,
                                                                              jint entrance) {
    ph::warp::arm(int(course), int(map), int(entrance));
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevWarpCancel)(JNIEnv*, jclass) { ph::warp::disarm(); }

extern "C" JNIEXPORT jstring JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevWarpText)(JNIEnv* env, jclass) {
    return env->NewStringUTF(ph::warp::armed_text().c_str());  // ("" when none armed)
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevSetOverlay)(JNIEnv*, jclass, jboolean on) {
    if (Shared* s = g_dev_shared.load()) s->debug_overlay = on != JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevSetSpeed)(JNIEnv*, jclass, jint speed) {
    if (Shared* s = g_dev_shared.load()) s->debug_speed = std::clamp(int(speed), 0, 3);  // 1x, 2x, 4x, unpaced
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevSetHold)(JNIEnv*, jclass, jboolean on) {
    if (Shared* s = g_dev_shared.load()) s->debug_hold = on != JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevStep)(JNIEnv*, jclass) {
    if (Shared* s = g_dev_shared.load()) s->debug_step = true;
}

extern "C" JNIEXPORT void JNICALL NTR_JNI(NTR_INPUT_CLASS, nativeDevDebugState)(JNIEnv*, jclass, jboolean load) {
    if (Shared* s = g_dev_shared.load()) (load != JNI_FALSE ? s->state_load : s->state_save) = kDebugSlot;
}
#endif

int main(int argc, char** argv) {
    // ---- arguments ----
    fs::path rom_path, save_path, data_dir, script_path, module_path = ntr::default_module_path();
    uint64_t exit_after = 0;
    int pad_mode_arg = -1;  // --pad-mode
    bool dev_arg = false;
    fs::path load_state_arg;
    std::string warp_arg;          // --warp COURSE
    int warp_map_arg = 0, warp_entrance_arg = 0;
    bool fullscreen_arg = false, unpaced = false, read_only_save = false, continue_arg = false, wide_arg = false, wide21_arg = false, wide1610_arg = false;
    bool fps_probe_arg = false, hd_text_arg = false, setup_arg = false, no_launcher_arg = false;
    int migrate_arg = 0;
    Migration migration;
    bool perf_log_arg = false;
    bool interpolate_arg = false, gx_probe_arg = false, gx_check_arg = false;
    uint64_t gx_dump_arg = 0;
    std::string renderer_arg, textures_arg;
    int scale_arg = 0, fixes_arg = -1, language_arg = -2;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const bool has = i + 1 < argc;
        if (a == "--save-file" && has) save_path = argv[++i];
        else if (a == "--data-dir" && has) data_dir = argv[++i];
        else if (a == "--input-script" && has) script_path = argv[++i];
        else if (a == "--exit-after-frames" && has) exit_after = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--module" && has) module_path = argv[++i];
        else if (a == "--renderer" && has) renderer_arg = argv[++i];
        else if (a == "--scale" && has) scale_arg = std::atoi(argv[++i]);
        else if (a == "--fullscreen") fullscreen_arg = true;
        else if (a == "--unpaced") unpaced = true;
        else if (a == "--dev") dev_arg = true;
        else if (a == "--load-state" && has) load_state_arg = argv[++i];
        else if (a == "--warp" && has) {
            warp_arg = argv[++i];
            const auto number = [&](int& out) {  // (the optional map, then entrance: plain numbers)
                if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') out = std::atoi(argv[++i]);
            };
            number(warp_map_arg);
            number(warp_entrance_arg);
        }
        else if (a == "--read-only-save") read_only_save = true;
        else if (a == "--continue") continue_arg = true;
        else if (a == "--start-slot" && has) migration.slot = std::atoi(argv[++i]);  // (Android Migrate: ROM, --module given)
        else if (a == "--migrate" && has) migrate_arg = std::atoi(argv[++i]);  // (PC: Migrate that slot, no launcher)
        else if (a == "--wide") wide_arg = true;
        else if (a == "--wide21") wide_arg = wide21_arg = true;
        else if (a == "--wide1610") wide_arg = wide1610_arg = true;
        else if (a == "--fps-probe") fps_probe_arg = true;
        else if (a == "--interpolate") interpolate_arg = true;
        else if (a == "--perf-log") perf_log_arg = true;
        else if (a == "--gx-probe") gx_probe_arg = true;
        else if (a == "--gx-check") gx_check_arg = true;
        else if (a == "--gx-dump-at-frame" && has) gx_dump_arg = std::strtoull(argv[++i], nullptr, 10);
        else if (a == "--textures" && has) textures_arg = argv[++i];
        else if (a == "--pad-mode" && has) {
            const std::string m = argv[++i];
            pad_mode_arg = m == "auto" ? 0 : m == "controller" ? 1 : m == "touch" ? 2 : -2;
            if (pad_mode_arg == -2) {
                std::fprintf(stderr, "--pad-mode takes auto, controller or touch, not %s\n", m.c_str());
                return 2;
            }
        }
        else if (a == "--fixes" && has) fixes_arg = std::atoi(argv[++i]);
        else if (a == "--language" && has) {
            language_arg = parse_language(argv[++i]);
            if (language_arg < kLangAuto) {
                std::fprintf(stderr, "unknown language %s (expected auto, en, fr, es, ja, de or it)\n", argv[i]);
                return 2;
            }
        }
        else if (a == "--hd-text") hd_text_arg = true;
        else if (a == "--setup") setup_arg = true;
        else if (a == "--no-launcher") no_launcher_arg = true;  // (PC: build the game again from the kept ROM, or a new one)
        else if (a == "--no-settings") {}  // (accepted: tests never write settings anyway, see below)
        else if (!a.empty() && a[0] != '-' && rom_path.empty()) rom_path = a;
        else {
            std::fprintf(stderr, "unknown option %s\n", a.c_str());
            return 2;
        }
    }
    const bool testing = !script_path.empty() || exit_after != 0;

    // Fingers are handled as fingers (the touch screen), not as a pretend mouse.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const fs::path base = SDL_GetBasePath() ? fs::path(SDL_GetBasePath()) : fs::path(".");

    // ---- where settings and saves live: --data-dir, else data\ next to the program (portable.txt), else per user ----
    std::error_code ec;
    if (data_dir.empty()) {
        if (fs::exists(base / "portable.txt", ec)) {
            data_dir = base / "data";
        } else if (char* pref = SDL_GetPrefPath("PH-Recomp", PH_DATA_NAME)) {
            data_dir = pref;
            SDL_free(pref);
        }
    }
    // Everything printed from here on also goes to <data>/log.txt (log_file.hpp), for bug reports.
    if (!testing) {
        ntr::log::start(data_dir);
        std::fprintf(stderr, "%s, %s\n", kTitle, SDL_GetPlatform());
        if (const std::string cpu = ntr::cpu_model(); !cpu.empty())
            std::fprintf(stderr, "cpu: %s, %d threads\n", cpu.c_str(), SDL_GetNumLogicalCPUCores());
    }
#ifdef __ANDROID__
    // A shell APK (built with -PphShell) carries no game: the game is built on the phone from the player's ROM into
    // game/libph_game.so in the app's files (LauncherActivity + GameBuilder), so a change to the program needs only the
    // small APK reinstalled. A module there is used in either APK.
    // (SDL_GetBasePath is not the files dir on Android: use the internal storage path.)
    if (const char* files = SDL_GetAndroidInternalStoragePath();
        files && module_path == ntr::default_module_path() && fs::exists(fs::path(files) / "game" / "libph_game.so", ec))
        module_path = fs::path(files) / "game" / "libph_game.so";
#endif
#ifdef PH_PC_SETUP
    // No ph_game next to the program (a release download): the game lives in the data folder, built here from the
    // player's ROM on the first start (or with --setup); the ROM is kept there too.
    if (module_path == ntr::default_module_path() && !fs::exists(module_path, ec)) {
        module_path = data_dir / "game" / ntr::default_module_path().filename();  // (ph_game.dll, libph_game.so)
        // (a migration's build of another ROM, left by the last run: Windows keeps the module it loaded until the
        // program ends, so it is removed here, the next time)
        if (!migrate_arg) fs::remove_all(data_dir / "migrate", ec);
        const bool rom_beside = fs::exists(base / "rom" / "azee.nds", ec) || fs::exists(base / "rom" / "azep.nds", ec);
        if (rom_path.empty() && !rom_beside) rom_path = kept_rom(data_dir);
        // The built game belongs to the exe that built it (its runtime, recompiler and hook lists): a new exe (an
        // update) rebuilds it from the kept ROM, without asking. game/ph_game.id holds the builder exe's SHA-1.
        const fs::path id_path = data_dir / "game" / "ph_game.id";
        std::string exe_id;
        if (const std::string exe = ntr::win_exe_path(); !exe.empty())
            if (const std::vector<uint8_t> bytes = read_file(fs::u8path(exe)); !bytes.empty())
                exe_id = ntr::to_hex(ntr::sha1(bytes));
        std::string built_id;
        if (std::ifstream f(id_path); f) std::getline(f, built_id);
        const bool stale = !exe_id.empty() && built_id != exe_id;
        if (setup_arg || stale || !fs::exists(module_path, ec)) {
            if (rom_path.empty() && rom_beside)
                rom_path = fs::exists(base / "rom" / "azee.nds", ec) ? base / "rom" / "azee.nds" : base / "rom" / "azep.nds";
            if (!first_run_setup(data_dir, rom_path, module_path)) return 0;
            if (!exe_id.empty()) std::ofstream(id_path) << exe_id << '\n';
        }
        // The launcher (Change ROM, Rebuild game, settings) before the game; scripted tests and --continue skip it.
        if (!testing && !continue_arg && !no_launcher_arg) {
            const int chosen = run_launcher(data_dir, rom_path, module_path, id_path, exe_id, migration);
            if (chosen == 0) return 0;
            continue_arg = chosen == 2;
        }
        if (migrate_arg > 0 && !prepare_migration(data_dir, rom_path.empty() ? kept_rom(data_dir) : rom_path,
                                                  migrate_arg, false, migration))
            return 1;
        // Migrate: the game runs with the state's ROM, built in migrate\ (the save file stays the same one).
        if (migration.slot && !migration.rom.empty())
            rom_path = migration.rom, module_path = migration.module, continue_arg = false;
    }
#endif
    if (rom_path.empty()) {
        if (fs::exists(base / "rom" / "azep.nds", ec) && !fs::exists(base / "rom" / "azee.nds", ec))
            rom_path = base / "rom" / "azep.nds";
        else
            rom_path = base / "rom" / "azee.nds";
    }
    const fs::path settings_path = data_dir / "settings.ini";
    ph::temple::set_dir(data_dir);

    // ---- the ROM and the recompiled game ----
    std::vector<uint8_t> rom = read_file(rom_path);
    if (rom.empty()) return error_box("Cannot read the game ROM: " + rom_path.string()), 1;
    const ntr::Sha1Digest rom_digest = ntr::sha1(rom);
    const ntr::KnownRom* known = ntr::find_known_rom(rom_digest);
    if (!known || !known->supported || !ph::select_release(known->game_code))
        return error_box(rom_path.string() + " is not a supported Phantom Hourglass dump (USA or Europe, clean or patched)."), 1;
    ph::set_ptbr_glyph_remap(known->region && std::strstr(known->region, "PT-BR") != nullptr);
    if (save_path.empty()) {
        std::string lower_code = known->game_code;
        for (char& ch : lower_code)
            if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
        save_path = data_dir / "saves" / (lower_code + ".sav");
    }
    ntr::GameCode code;
    std::string error, module_rom;  // (module_rom: the module's ROM SHA-1; PH checks the game code, below)
    if (!ntr::load_game_module(module_path, code, module_rom, error)) return error_box(error), 1;
    if (!code.game_code.empty() && code.game_code != known->game_code)
        return error_box("The recompiled game module (" + module_path.string() + ") was built for " + code.game_code +
                         ", not " + known->game_code + ": rebuild it (python scripts/build.py build) with the matching ROM."),
               1;
    std::vector<ScriptStep> script;
    if (!script_path.empty() && !load_script(script_path, script, error)) return error_box(error), 1;

    Settings settings = testing ? Settings{} : load_settings(settings_path);
    if (testing) settings.language = kLangEn;  // scripted tests stay deterministic unless --language overrides it
    if (fullscreen_arg) settings.fullscreen = true;
    if (wide_arg) settings.wide = true;
    if (pad_mode_arg >= 0) settings.pad_mode = pad_mode_arg;
    if (wide21_arg) settings.wide_mode = 2;
    if (wide1610_arg) settings.wide_mode = 3;
    if (textures_arg == "pixels") settings.textures = 0;
    else if (textures_arg == "smooth") settings.textures = 1;
    else if (textures_arg == "sharp") settings.textures = 2;
    else if (textures_arg == "xbr") settings.textures = 3;
    if (fixes_arg >= 0 && fixes_arg <= 3) settings.fixes = fixes_arg;
    if (language_arg >= kLangAuto) settings.language = language_arg;
    if (hd_text_arg) settings.hd_text = true;
    if (interpolate_arg) settings.interp = true;
    // The frame timing log (perf_log.hpp): always the summaries in perf.txt; the developer option (or --perf-log)
    // also writes them to the log, with every slow frame and melonDS's render time.
    // (--perf-log is for this run only, not saved. On Android the launcher's switch passes it: settings.ini's is not used.)
#ifdef __ANDROID__
    const bool perf_on = perf_log_arg;
#else
    const bool perf_on = perf_log_arg || settings.perf_log;
#endif
    ntr::perf::set_enabled(perf_on);
    ntr::set_render_timing(perf_on);
    if (!testing) {
        ntr::perf::start(data_dir, std::string(kTitle) + " on " + SDL_GetPlatform() + ", " +
                                      std::to_string(SDL_GetNumLogicalCPUCores()) + " CPU threads");
    }
    // "opengl" = "gpu" (melonDS's OpenGL renderer), the name ST and phoneperf use.
    if (renderer_arg == "gpu" || renderer_arg == "opengl") settings.gpu = true, settings.compute = false;
    else if (renderer_arg == "compute") settings.gpu = settings.compute = true;
    else if (renderer_arg == "software") settings.gpu = false;
    if (std::find(std::begin(kScales), std::end(kScales), scale_arg) != std::end(kScales)) settings.scale = scale_arg;
#ifdef __ANDROID__
    settings.layout = Layout::Bottom;  // (on the phone the on-screen pad chooses the screens: it starts on the touch screen)
#endif
    ntr::pad::fps = settings.fps;
    ntr::pad::fps_corner = settings.fps_corner;
    ph::set_hd_text_enabled(settings.hd_text || settings.subtitles);

    // ---- window: the largest whole multiple of the DS screen that fits the desktop with room to spare ----
    SDL_Rect usable{0, 0, 1280, 720};
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable);
    const int scale = std::max(1, std::min(int(usable.w * 0.9) / kW, int(usable.h * 0.85) / kH));
    ntr::set_gl_attributes();
#ifdef __ANDROID__
    const SDL_WindowFlags window_flags = SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_OPENGL;
#else
    const SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_OPENGL;
#endif
    SDL_Window* window = SDL_CreateWindow(kTitle, kW * scale, kH * scale, window_flags);
    if (!window) return error_box(std::string("Cannot open a window: ") + SDL_GetError()), 1;
    SDL_SetWindowMinimumSize(window, kW, kH);
    if (settings.fullscreen) SDL_SetWindowFullscreen(window, true);


    // ---- sound: 48 kHz stereo, as the runtime makes it ----
    const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 48000};
    SDL_AudioStream* audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (audio) SDL_ResumeAudioStreamDevice(audio);
    else std::fprintf(stderr, "audio: %s (playing without sound)\n", SDL_GetError());

    // ---- the game, on its own thread with a large stack (the recompiled code nests deeply) ----
    const bool is_europe = std::strcmp(known->game_code, "AZEP") == 0;
    // A D-pad or button-controls patched ROM plays Link with its own code: then no Button actions here.
    // (PH_PAD_HOOKS_ON_PATCHED=1, for testing: our own code at the patch's places, which it then replaces - each of
    // them as on a clean ROM.)
    const bool rom_patched = std::strstr(known->region, "patch") != nullptr && !std::getenv("PH_PAD_HOOKS_ON_PATCHED");
    if (std::error_code ec; fs::exists(data_dir / "pad-debug.txt", ec)) ph::padhooks::set_debug(true);  // (testing)
    Shared shared;
#ifdef __ANDROID__
    {  // (the menu's Dev rows: PhMenu.java's calls, above; cleared before `shared` goes)
        std::lock_guard<std::mutex> lock(g_dev_mutex);
        g_dev_data_dir = data_dir;
    }
    g_dev_shared = &shared;
    struct DevGone {
        ~DevGone() { g_dev_shared = nullptr; }
    } dev_gone;
#endif
    shared.view = settings;
    shared.europe = is_europe;
    shared.rom_patched = rom_patched;
    shared.shot_dir = data_dir / "screenshots";
    shared.state_dir = data_dir / "states";
    // Developer: the test state library on the menu (--dev, or dev=1 by hand), and a state to start from.
    const bool dev = dev_arg || settings.dev;
    std::vector<TestState> test_states = dev ? list_test_states(data_dir) : std::vector<TestState>{};
    [[maybe_unused]] int test_state_pick = 0;
    shared.debug_about = std::string(known->game_code) + " " + known->description + "  build " +
#ifdef PH_BUILD_LABEL
                         PH_BUILD_LABEL;
#else
                         "dev";
#endif  // (the PC menu; Android: --load-state only for now)
    if (!load_state_arg.empty()) {
        std::error_code ec;
        fs::path f = load_state_arg;
        if (!fs::exists(f, ec)) f = data_dir / "teststates" / load_state_arg;
        if (!fs::exists(f, ec) && f.extension() != ".state") f += ".state";
        if (!fs::exists(f, ec)) return error_box("--load-state: no such state: " + load_state_arg.string()), 2;
        shared.test_state_load = f;  // (taken by the game thread once it runs)
    }
    [[maybe_unused]] int warp_pick = 0, warp_map_pick = 0, warp_entrance_pick = 0;  // (the Dev category's Warp to rows)
    if (!warp_arg.empty()) {
        const int course = ph::warp::parse_course(warp_arg);
        if (course < 0) return error_box("--warp: no such course: " + warp_arg + " (0-70 or a name such as isle_main)"), 2;
        ph::warp::arm(course, warp_map_arg, warp_entrance_arg);
        warp_pick = course, warp_map_pick = warp_map_arg, warp_entrance_pick = warp_entrance_arg;
    }
    shared.achievements.load(data_dir / "saves" / "achievements.txt", read_only_save || testing);
    ph::live_achievements.store(&shared.achievements);
    Host host(shared, window, audio, std::move(script), exit_after, unpaced);
    host.set_start_slot(migration.slot);
    // (a benchmark, --exit-after-frames without a script, may start from the resume state: --continue)
    // (Migrate writes no resume state: it would be one of the other ROM)
    host.set_resume(continue_arg && script_path.empty(), !testing && !migration.slot);
#ifdef __ANDROID__
    const bool lifecycle_watch_registered = SDL_AddEventWatch(watch_android_lifecycle, &shared);
    if (!lifecycle_watch_registered) std::fprintf(stderr, "android: could not register SDL lifecycle event watch: %s\n", SDL_GetError());
#endif
    GameThreadArgs args{&shared, window, &host, std::move(rom), code, {}};
    args.options.save_data = read_file(save_path);
    args.options.console_name = "Link";
    args.options.language = resolve_language(settings.language, is_europe);
    args.options.fps_probe = fps_probe_arg;
    args.options.gx_probe = gx_probe_arg;
    args.options.gx_check = gx_check_arg;
    args.options.gx_dump_at_frame = gx_dump_arg;
    args.options.video = video_for(settings);
    ph::set_wide_extra(args.options.video.wide_extra);
    std::fprintf(stderr, "save: %s (%zu bytes), language: %s\n", save_path.string().c_str(), args.options.save_data.size(),
                 language_name(args.options.language));
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, reinterpret_cast<void*>(&game_thread));
    SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, "game");
    SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 64 * 1024 * 1024);
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, &args);
    SDL_Thread* thread = SDL_CreateThreadWithProperties(props);
    SDL_DestroyProperties(props);
    if (!thread) return error_box(std::string("Cannot start the game: ") + SDL_GetError(), window), 1;

#ifdef __ANDROID__
    // The phone's fallback when the game thread has no OpenGL ES: this thread draws with SDL's renderer.
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    while (shared.gl_display.load() == 0 && !shared.game_done) SDL_Delay(5);
    if (shared.gl_display.load() < 0) {
        renderer = SDL_CreateRenderer(window, nullptr);
        if (!renderer) return error_box(std::string("Cannot draw to the window: ") + SDL_GetError(), window), 1;
        SDL_SetRenderVSync(renderer, 1);
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kW, kH * 2);
        if (!texture) return error_box(std::string("Cannot create the screen texture: ") + SDL_GetError(), window), 1;
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);  // (the DS pictures' alpha byte is not opacity)
    }
#endif

    // ---- main loop: events, input, the menu, saving (and on Android, drawing) ----
    SDL_Gamepad* pad = nullptr;
    // Opens the first connected pad. Called at the start too: a pad that was already plugged in sent its "added"
    // event before this loop ran (on PC the launcher, which runs first, took it and closed its pads), so waiting
    // for that event left the pad dead until it was reconnected.
    auto open_first_pad = [&] {
        int count = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
            if (count > 0) pad = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }
    };
    open_first_pad();
    auto flush_save = [&] {
        std::vector<uint8_t> data;
        bool backup = false;
        {
            std::lock_guard<std::mutex> lock(shared.save_mutex);
            if (!shared.save_dirty) return;
            shared.save_dirty = false;
            data = shared.save;
            backup = shared.save_backup_pending;
            shared.save_backup_pending = false;
        }
        if (read_only_save) return;
        if (backup) {  // the first save since a state was loaded: the file as it was, kept
            std::error_code ec;
            fs::copy_file(save_path, fs::path(save_path.string() + ".bak-before-state"),
                          fs::copy_options::overwrite_existing, ec);
        }
        if (!write_file_atomic(save_path, data)) std::fprintf(stderr, "save: cannot write %s\n", save_path.string().c_str());
    };
    // Quitting: first the resume state (for Continue), at the game's next moment; quit without it after a while.
    uint64_t quit_deadline = 0;
    auto request_quit = [&] {
        if (testing || migration.slot || shared.started.load() != 1 || quit_deadline || shared.resume_done.load()) {
            shared.quit = true;
            return;
        }
        quit_deadline = SDL_GetTicks() + 7000;  // (the runtime gives up after about five seconds)
        shared.state_save = kResumeSlot;
    };
#ifndef __ANDROID__
    // (On the phone the start screen has a Continue button.)
    if (migration.slot)
        shared.say("Migrating slot " + std::to_string(migration.slot) +
                       ": save in the game (Menu, Save), then close the game", 24 * 3600 * 1000);
    else if (!testing && !continue_arg && !resume_time(shared.state_dir).empty())
        shared.say("F9: continue from where you quit", 8000);
#endif
#ifndef __ANDROID__
    ntr::Menu menu;
#endif
    bool menu_open = false;
    // Sends the settings (and the menu) to the game thread; `video`: the renderer changed too.
    auto publish = [&](bool video) {
        std::lock_guard<std::mutex> lock(shared.view_mutex);
        shared.view = settings;
#ifndef __ANDROID__
        shared.menu_open = menu.open;
        shared.menu_selected = menu.selected;
        shared.menu_page = menu.page;
        shared.menu_category = menu.category;
        shared.menu_capture = menu.capture;
        shared.menu_bind_focus = menu.bind_focus;
        shared.menu_ach_filter = menu.ach_filter;
        shared.menu_ach_scroll = menu.ach_scroll;
        shared.menu_ach_reset_confirm = menu.ach_reset_confirm;
        menu_open = menu.open;
#endif
        if (video) shared.video_dirty = true;
    };
    auto set_fullscreen = [&](bool on) {
        settings.fullscreen = on;
        SDL_SetWindowFullscreen(window, on);
    };
#ifndef __ANDROID__
    // The menu: what it shows, and what a key or click in it did.
    auto menu_state = [&] {
        ntr::MenuState ms{settings.layout, settings.gpu, settings.scale, settings.smooth, settings.fps,
                         settings.fullscreen, shared.gpu_failed.load(), settings.slot, slot_times(shared.state_dir)};
        ms.fps_corner = settings.fps_corner;
        ms.stretch = settings.stretch;
        ms.resume_time = resume_time(shared.state_dir);
        ms.stick = settings.stick;
        ms.wide = settings.wide;
        ms.wide_mode = settings.wide_mode;
        ms.textures = settings.textures;
        ms.fixes = settings.fixes;
        ms.interp = settings.interp;
        ms.compute = settings.compute;
        ms.language = settings.language;
        ms.europe = is_europe;
        ms.hd_text = settings.hd_text;
        ms.unpaced = ntr::pad::unpaced.load();
        ms.subtitles = settings.subtitles;
        ms.buttons = settings.buttons;
        ms.pad_play = settings.pad_play;
        ms.pad_mode = settings.pad_mode;
        ms.rom_patched = rom_patched;
        ms.dev = dev;
        if (dev) {
            if (menu.category == 4) test_states = list_test_states(data_dir);  // (files added while it runs show up)
            for (const TestState& t : test_states) ms.test_states.push_back(t.label);
            ms.test_state = test_state_pick;
            ms.debug_overlay = shared.debug_overlay.load();
            ms.debug_speed = shared.debug_speed.load();
            ms.debug_hold = shared.debug_hold.load();
            for (int c = 0; c < ph::warp::kCourseCount; c++) ms.warp_courses.push_back(ph::warp::course_label(c));
            ms.warp_course = warp_pick, ms.warp_map = warp_map_pick, ms.warp_entrance = warp_entrance_pick;
            ms.warp_armed = ph::warp::armed();
        }
        if (menu.page == 2) ms.achievements = shared.achievements.snapshot();
        if (dev) {  // (for the game thread, which draws the menu)
            std::lock_guard<std::mutex> lock(shared.dev_menu_mutex);
            shared.dev_menu = ms;
        }
        return ms;
    };
    auto menu_done = [&](const ntr::MenuState& ms, ntr::MenuResult r) {
        const bool video = ms.gpu != settings.gpu || ms.compute != settings.compute || ms.scale != settings.scale ||
                           ms.wide != settings.wide || (ms.wide && ms.wide_mode != settings.wide_mode) ||
                           ms.textures != settings.textures || ms.fixes != settings.fixes ||
                           ms.interp != settings.interp;
        const bool lang_changed = ms.language != settings.language;
        if (r == ntr::MenuResult::Quit) request_quit();
        settings.layout = ms.layout, settings.gpu = ms.gpu, settings.scale = ms.scale;
        settings.smooth = ms.smooth, settings.fps = ms.fps, settings.slot = ms.slot;
        settings.fps_corner = ms.fps_corner, settings.stretch = ms.stretch;
        settings.stick = ms.stick;
        settings.buttons = ms.buttons;
        settings.pad_play = ms.pad_play;
        settings.pad_mode = ms.pad_mode;
        settings.wide = ms.wide;
        if (ms.wide) settings.wide_mode = ms.wide_mode;
        settings.textures = ms.textures;
        settings.fixes = ms.fixes;
        settings.interp = ms.interp;
        settings.compute = ms.compute;
        settings.language = ms.language;
        ntr::pad::unpaced = ms.unpaced;  // (not saved: every start is paced again)
        if (ms.hd_text != settings.hd_text || ms.subtitles != settings.subtitles) {
            settings.hd_text = ms.hd_text;
            settings.subtitles = ms.subtitles;
            ph::set_hd_text_enabled(settings.hd_text || settings.subtitles);
        }
        if (ms.fullscreen != settings.fullscreen) set_fullscreen(ms.fullscreen);
        ntr::pad::fps = settings.fps;
        ntr::pad::fps_corner = settings.fps_corner;
        if (lang_changed) {
            if (!testing) save_settings(settings_path, settings);
            shared.say("Language applies on next launch (not Continue)", 5000);
        }
        if (r == ntr::MenuResult::SaveState) shared.state_save = settings.slot;
        if (r == ntr::MenuResult::LoadState) {  // (back to the game to see it)
            shared.state_load = settings.slot;
            menu.open = false;
        }
        if (r == ntr::MenuResult::Continue) {
            shared.state_load = kResumeSlot;
            menu.open = false;
        }
        test_state_pick = ms.test_state;
        if (dev) warp_pick = ms.warp_course, warp_map_pick = ms.warp_map, warp_entrance_pick = ms.warp_entrance;
        if (r == ntr::MenuResult::WarpArm && dev) {
            ph::warp::arm(warp_pick, warp_map_pick, warp_entrance_pick);
            menu.open = false;  // (back to the game: take any exit)
        }
        if (r == ntr::MenuResult::WarpCancel && dev) ph::warp::disarm();
        if (dev) menu_state();  // (the rows as changed, for the menu drawn next)
        if (dev) {
            shared.debug_overlay = ms.debug_overlay;
            shared.debug_speed = ms.debug_speed;
            if (ms.debug_hold && !shared.debug_hold.load()) menu.open = false;  // (the paused game thread draws the menu)
            shared.debug_hold = ms.debug_hold;
        }
        if (r == ntr::MenuResult::DebugSave && dev) shared.state_save = kDebugSlot;
        if (r == ntr::MenuResult::DebugLoad && dev) {
            shared.state_load = kDebugSlot;
            menu.open = false;
        }
        if (r == ntr::MenuResult::OpenLog && dev) {
            std::error_code ec;
            const auto u8 = fs::absolute(data_dir / "log.txt", ec).generic_u8string();
            const std::string url = "file:///" + std::string(u8.begin(), u8.end());
            if (!SDL_OpenURL(url.c_str())) shared.say("Cannot open " + url);
        }
        if (r == ntr::MenuResult::LoadTestState && !test_states.empty()) {  // (developer: back to the game to see it)
            const size_t at = size_t(std::clamp(ms.test_state, 0, int(test_states.size()) - 1));
            std::lock_guard<std::mutex> lock(shared.test_state_mutex);
            shared.test_state_load = test_states[at].file;
            menu.open = false;
        }
        if (r == ntr::MenuResult::ResetAchievements) {
            shared.achievements.reset_all();
            shared.say("Achievements reset");
        }
        if (r == ntr::MenuResult::ReportBug) {
            // The report file in the data folder, then the folder and GitHub's new-issue page (the browser over a
            // windowed game).
            if (!testing) save_settings(settings_path, settings);
            ntr::perf::flush();  // (the report has the frame timing too)
            ntr::BugReportInfo info{data_dir, known->game_code, known->description, ntr::to_hex(rom_digest),
                                   renderer_text(settings)};
            std::string report_error;
            const fs::path report = ntr::write_bug_report(info, report_error);
            if (!report.empty()) {
                if (settings.fullscreen) set_fullscreen(false);
                menu.open = false;
                ntr::open_bug_report(report, info, report_error);
            }
            if (!report_error.empty()) error_box(report_error, window);
            else shared.say("Bug report saved: attach " + report.filename().string() + " to the GitHub page", 8000);
        }
        publish(video);
    };
#endif
    uint64_t last_flush = SDL_GetTicks();
    uint64_t fps_since = SDL_GetTicks(), fps_frames = 0;
    // The finger on the touch screen (phones, touch PCs): the first one down is the stylus.
    SDL_FingerID finger = 0;
    bool finger_down = false;
    uint64_t start_closed_menu_at = 0;  // when a gamepad's Start (alone) last closed this menu
    bool hold_back_start = false;        // the menu closed by Start: the game doesn't get it until it is let go
    int menu_tap = 0;  // a gamepad's Start: main-loop turns left of a tap on the game's Menu button
    float finger_x = 0, finger_y = 0;  // window pixels
    std::vector<uint32_t> pixels(size_t(kW) * kH * 2);
    while (!shared.game_done) {
#ifdef __ANDROID__
        if (shared.background_event.exchange(false)) {
            if (audio) SDL_PauseAudioStreamDevice(audio);
            flush_save();
        }
        if (shared.foreground_event.exchange(false)) {
            if (audio) SDL_ResumeAudioStreamDevice(audio);
        }
#endif
        SDL_Event e;
        int win_pw = 1, win_ph = 1;
        SDL_GetWindowSizeInPixels(window, &win_pw, &win_ph);
        const float density = std::max(0.1f, SDL_GetWindowPixelDensity(window));
#ifndef __ANDROID__
        const float ui = std::max(1.0f, SDL_GetWindowDisplayScale(window));
#endif
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT: request_quit(); break;
                case SDL_EVENT_TERMINATING: shared.quit = true; break;  // (no time left for anything)
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_CANCELED: {
                    if (e.type == SDL_EVENT_FINGER_DOWN && !finger_down) finger = e.tfinger.fingerID, finger_down = true;
                    if (!finger_down || e.tfinger.fingerID != finger) break;
                    finger_x = e.tfinger.x * float(win_pw);
                    finger_y = e.tfinger.y * float(win_ph);
                    if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) finger_down = false;
                    break;
                }
                case SDL_EVENT_GAMEPAD_ADDED:
                    if (!pad) pad = SDL_OpenGamepad(e.gdevice.which);
                    break;
                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) {
                        SDL_CloseGamepad(pad), pad = nullptr;
                        open_first_pad();  // another pad still connected takes over
                    }
                    break;
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
                    const int b = e.gbutton.button;
#ifndef __ANDROID__
                    if (menu.open && menu.capture >= 0) {  // the pad editor waits for this button
                        ntr::MenuState ms = menu_state();
                        menu_done(ms, menu.bind_input(b, 0, ms));
                        break;
                    }
                    const int ds = ntr::ds_of_pad(settings.buttons, b);  // (the DS button it is, -1: none)
                    // Select + Start, either one first: opens or closes this menu (issue #24).
                    const auto held_ds = [&](int d) {
                        const int other = settings.buttons.pad[size_t(d)];
                        return other >= 0 && SDL_GetGamepadButton(pad, SDL_GamepadButton(other));
                    };
                    const bool combo = pad && ((ds == ntr::kDsStart && held_ds(ntr::kDsSelect)) ||
                                               (ds == ntr::kDsSelect && held_ds(ntr::kDsStart)));
                    if (combo && !testing) {
                        // (Start first, then Select: Start alone already closed the menu - the chord is the same press)
                        if (!menu.open && SDL_GetTicks() - start_closed_menu_at < 500) break;
                        menu.open = !menu.open;
                        if (!menu.open) hold_back_start = true;
                        publish(false);
                        break;
                    }
                    if (menu.open) {  // the gamepad drives the menu as the keyboard does
                        SDL_Scancode k = SDL_SCANCODE_UNKNOWN;
                        switch (ds) {  // (by the map: the DS's A chooses wherever the player put it)
                            case ntr::kDsUp: k = SDL_SCANCODE_UP; break;
                            case ntr::kDsDown: k = SDL_SCANCODE_DOWN; break;
                            case ntr::kDsLeft: k = SDL_SCANCODE_LEFT; break;
                            case ntr::kDsRight: k = SDL_SCANCODE_RIGHT; break;
                            case ntr::kDsA: k = SDL_SCANCODE_RETURN; break;
                            case ntr::kDsB:
                            case ntr::kDsStart: k = SDL_SCANCODE_ESCAPE; break;
                            case ntr::kDsL: k = SDL_SCANCODE_PAGEUP; break;    // category
                            case ntr::kDsR: k = SDL_SCANCODE_PAGEDOWN; break;
                            case ntr::kDsSelect: k = SDL_SCANCODE_TAB; break;  // next page
                            case ntr::kDsX: k = SDL_SCANCODE_S; break;         // save states: save
                            case ntr::kDsY: k = SDL_SCANCODE_L; break;         // ...load
                            default: break;
                        }
                        if (k != SDL_SCANCODE_UNKNOWN) {
                            ntr::MenuState ms = menu_state();
                            menu_done(ms, menu.key(k, ms));
                            if (ds == ntr::kDsStart && !menu.open) start_closed_menu_at = SDL_GetTicks(), hold_back_start = true;
                        }
                        break;
                    }
                    if (b == SDL_GAMEPAD_BUTTON_LEFT_STICK && !testing) {  // L3: swap the screen shown (issue #28)
                        settings.layout = settings.layout == Layout::Top ? Layout::Bottom : Layout::Top;
                        publish(false);
                        break;
                    }
                    // Start: also a tap on the game's Menu button, which is on the touch screen (issue #24).
                    if (ds == ntr::kDsStart && !testing) menu_tap = 6;
#else
                    // The phone, as on PC: Start also taps the game's Menu button (not with Select held: that is the
                    // app's menu, GameActivity.java).
                    if (ntr::ds_of_pad(settings.buttons, b) == ntr::kDsStart && !testing) {
                        const int select_pad = settings.buttons.pad[size_t(ntr::kDsSelect)];
                        if (!(select_pad >= 0 && SDL_GetGamepadButton(pad, SDL_GamepadButton(select_pad)))) menu_tap = 6;
                    }
#endif
                    shared.pressed |= pad_button_bit(settings.buttons, b);
                    break;
                }
#ifndef __ANDROID__
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    if (testing) break;  // (a test run's input is its script's alone)
                    if (menu.open && e.button.button == SDL_BUTTON_LEFT) {
                        ntr::MenuState ms = menu_state();
                        menu_done(ms, menu.click(e.button.x * density, e.button.y * density, float(win_pw), float(win_ph),
                                                 ui, ms));
                    }
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    if (testing) break;
                    if (menu.open && menu.page == 2) {
                        ntr::MenuState ms = menu_state();
                        menu.wheel(e.wheel.y, ms);
                        publish(false);
                    }
                    break;
#endif
                case SDL_EVENT_KEY_DOWN: {
                    if (e.key.repeat || testing) break;  // (a test run's input is its script's alone)
                    const SDL_Scancode k = e.key.scancode;
#ifndef __ANDROID__
                    if (menu.open && menu.capture >= 0) {  // the pad editor waits for this key
                        ntr::MenuState ms = menu_state();
                        menu_done(ms, menu.bind_input(-1, int(k), ms));
                        break;
                    }
                    if (menu.open) {  // the menu has the keyboard
                        ntr::MenuState ms = menu_state();
                        menu_done(ms, menu.key(k, ms));
                        break;
                    }
                    if (k == SDL_SCANCODE_F1 || k == SDL_SCANCODE_ESCAPE) {
                        menu.open = true;
                        publish(false);
                        break;
                    }
#endif
                    shared.pressed |= key_bit(settings.buttons, k);
                    if (k == SDL_SCANCODE_F11 || (k == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT))) {
                        set_fullscreen(!settings.fullscreen);
                    } else if (k == SDL_SCANCODE_TAB) {  // swap the screen shown
                        settings.layout = settings.layout == Layout::Bottom ? Layout::Top : Layout::Bottom;
                    } else if (k == SDL_SCANCODE_F2) {  // both screens, stacked
                        settings.layout = settings.layout == Layout::Both ? Layout::Bottom : Layout::Both;
                    } else if (k == SDL_SCANCODE_F3) {  // sharp pixels / smooth
                        settings.smooth = !settings.smooth;
                    } else if (k == SDL_SCANCODE_F4) {  // FPS counter
                        settings.fps = !settings.fps;
                        ntr::pad::fps = settings.fps;
                    } else if (k == SDL_SCANCODE_F12) {  // screenshot of both screens
                        shared.shot_request = true;
                    } else if (k == SDL_SCANCODE_F5) {  // save state, to the slot chosen in the menu
                        shared.state_save = settings.slot;
                    } else if (k == SDL_SCANCODE_F8) {  // load it
                        shared.state_load = settings.slot;
                    } else if (k == SDL_SCANCODE_F9) {  // continue from where the game was quit
                        shared.state_load = kResumeSlot;
                    } else if (k == SDL_SCANCODE_F10 && dev) {  // developer: pause / run
                        shared.debug_hold = !shared.debug_hold.load();
                        shared.say(shared.debug_hold.load() ? "Paused (F7: one frame, F10: run)" : "Running");
                    } else if (k == SDL_SCANCODE_F7 && dev && shared.debug_hold.load()) {  // developer: one frame
                        shared.debug_step = true;
                    }
                    publish(false);
                    break;
                }
                default: break;
            }
        }

        // Buttons held (the keyboard's only while the menu is closed), fast-forward on the ` key.
        const bool* keys = SDL_GetKeyboardState(nullptr);
        shared.pad_connected = pad != nullptr;
        if (hold_back_start && !(gamepad_buttons(pad, settings.stick, settings.buttons) & ntr::KeyStart)) hold_back_start = false;
        shared.pad_mode = settings.pad_mode;
        shared.held = (menu_open ? 0u : keyboard_buttons(settings.buttons) | gamepad_buttons(pad, settings.stick, settings.buttons)) | ntr::pad::held.load();
        if (const uint32_t p = ntr::pad::pressed.exchange(0); p && !menu_open) shared.pressed |= p;
        if (hold_back_start) shared.held = shared.held & ~ntr::KeyStart, shared.pressed &= ~ntr::KeyStart;  // (on-screen presses)
        // The analog stick: the gamepad's left stick or the phone's on-screen one, whichever is pushed farther.
        if (const int want = ntr::pad::stick_mode.exchange(-1); want >= 0) settings.stick = want != 0;
        shared.stick_on = settings.stick && !menu_open;
        shared.pad_play = settings.pad_play && !rom_patched && !menu_open;
        {
            float sx = float(ntr::pad::stick_x.load()) / 1000.0f, sy = float(ntr::pad::stick_y.load()) / 1000.0f;
            if (pad && settings.stick) {
                const float gx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
                const float gy = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
                if (std::hypot(gx, gy) > std::hypot(sx, sy)) sx = gx, sy = gy;
            }
            shared.stick_x = int(std::clamp(sx, -1.0f, 1.0f) * 1000.0f);
            shared.stick_y = int(std::clamp(sy, -1.0f, 1.0f) * 1000.0f);
            // (the pointer on the game's screens takes the stick whatever the analog stick setting)
            float px = float(ntr::pad::stick_x.load()) / 1000.0f, py = float(ntr::pad::stick_y.load()) / 1000.0f;
            if (pad) {
                const float gx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
                const float gy = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
                if (std::hypot(gx, gy) > std::hypot(px, py)) px = gx, py = gy;
            }
            shared.pointer_stick_x = menu_open ? 0 : int(std::clamp(px, -1.0f, 1.0f) * 1000.0f);
            shared.pointer_stick_y = menu_open ? 0 : int(std::clamp(py, -1.0f, 1.0f) * 1000.0f);
        }
        shared.fast_forward = !menu_open && keys[SDL_SCANCODE_GRAVE];
        // The microphone: M / stick click provides generated noise for shouting; N plays the blow sample.
        shared.blow = (!menu_open && keys[SDL_SCANCODE_M]) ||
                      (pad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) || ntr::pad::blow.load();
        shared.blow_sample = (!menu_open && keys[SDL_SCANCODE_N]) || ntr::pad::blow_sample.load();
        // The lid: closed while C is held (or the pad's Lid button is on).
        ntr::set_lid_closed((!menu_open && keys[SDL_SCANCODE_C]) || ntr::pad::lid.load());
        // Choices from the Android app's on-screen pad and menu.
        bool changed = false;
        if (const int want = ntr::pad::show.exchange(-1); want >= 0 && want <= 2) settings.layout = Layout(want), changed = true;
        if (const int want = ntr::pad::smooth.exchange(-1); want >= 0) settings.smooth = want != 0, changed = true;
        if (const int want = ntr::pad::hd_text.exchange(-1); want >= 0) {
            settings.hd_text = want != 0;
            ph::set_hd_text_enabled(settings.hd_text || settings.subtitles);
            changed = true;
        }
        if (const int want = ntr::pad::subtitles.exchange(-1); want >= 0) {
            settings.subtitles = want != 0;
            ph::set_hd_text_enabled(settings.hd_text || settings.subtitles);
            changed = true;
        }
        if (const int want = ntr::pad::pad_play.exchange(-1); want >= 0) settings.pad_play = want != 0, changed = true;
        if (const int want = ntr::pad::pad_mode.exchange(-1); want >= 0) settings.pad_mode = want, changed = true;
        if (ntr::pad::pad_map_new.exchange(false)) {
            std::lock_guard<std::mutex> lock(ntr::pad::pad_map_mutex);
            ntr::parse_pad_map(ntr::pad::pad_map_text, settings.buttons);
            changed = true;
        }
        if (const int want = ntr::pad::stretch.exchange(-1); want >= 0) settings.stretch = want != 0, changed = true;
        bool video = false;
        if (const int want = ntr::pad::wide_mode.exchange(-1); want >= 0 && want <= 3) {
            const bool on = want != 0;
            const int mode = on ? want : settings.wide_mode;
            if (settings.wide != on || (on && settings.wide_mode != mode))
                settings.wide = on, settings.wide_mode = mode, changed = video = true;
        }
        if (const int want = ntr::pad::textures.exchange(-1); want >= 0 && want <= 3 && want != settings.textures)
            settings.textures = want, changed = video = true;
        if (const int want = ntr::pad::fixes.exchange(-1); want >= 0 && want <= 3 && want != settings.fixes)
            settings.fixes = want, changed = video = true;
        if (const int want = ntr::pad::interpolate.exchange(-1); want >= 0 && (want != 0) != settings.interp)
            settings.interp = want != 0, changed = video = true;
        if (const int want = ntr::pad::compute.exchange(-1); want >= 0 && (want != 0) != settings.compute)
            settings.compute = want != 0, changed = video = true;
        ntr::pad::compute_failed = shared.compute_failed.load();
        if (const int want = ntr::pad::video.exchange(-1); want >= 0) {  // (gpu << 8) | scale
            settings.gpu = (want >> 8) != 0;
            if (std::find(std::begin(kScales), std::end(kScales), want & 0xFF) != std::end(kScales)) settings.scale = want & 0xFF;
            changed = video = true;
        }
        ntr::pad::gpu_failed = shared.gpu_failed.load();
        if (ntr::pad::resume_request.exchange(false)) {  // (the phone's Quit, before it ends the app)
            shared.resume_done = false;
            if (testing || migration.slot || shared.started.load() != 1) shared.resume_done = true;
            else shared.state_save = kResumeSlot;
        }
        ntr::pad::resume_done = shared.resume_done.load();
        if (const int slot = ntr::pad::state_save.exchange(0); slot >= 1 && slot <= kSlots) shared.state_save = slot;
        if (const int slot = ntr::pad::state_load.exchange(0); slot >= 1 && slot <= kSlots) shared.state_load = slot;
        if (changed) publish(video);

        // The stylus: the mouse's left button or the finger, where the touch screen is shown.
        float mx = 0, my = 0;
        bool down = !menu_open && (SDL_GetMouseState(&mx, &my) & SDL_BUTTON_LMASK) && SDL_GetMouseFocus() == window;
        mx *= density, my *= density;  // (window coordinates to pixels)
        if (finger_down && !menu_open) down = true, mx = finger_x, my = finger_y;
        const int wide_extra = settings.wide ? shared.wide_extra.load() : 0, wide_layer = shared.wide_layer.load();
        ntr::Views views;
        ntr::Rect touch_rect;  // the touch screen where the stylus is on it
        bool on_touch = false;
        if (ntr::second::active()) {  // (two displays: as the game thread laid them out)
            int sw = 0, sh = 0;
            ntr::second::size(sw, sh);
            const ntr::DualViews d = ntr::compute_views_dual(float(win_pw), float(win_ph), float(sw), float(sh),
                                                           ntr::second::layer(), settings.stretch, wide_extra, wide_layer);
            views = d.views;
            float sx = 0, sy = 0;  // a finger on the second display, when it shows the touch screen (the AYN Thor)
            if (d.second_layer == 1 && !menu_open && ntr::second::finger(sx, sy) && d.second.w > 0 && d.second.contains(sx, sy))
                on_touch = true, touch_rect = d.second, mx = sx, my = sy;
        } else {
            const Layout shown = settings.layout == Layout::Top && shared.pointer_shown ? Layout::Bottom : settings.layout;
            views = ntr::compute_views(float(win_pw), float(win_ph), shown, settings.stretch, wide_extra, wide_layer);
        }
        if (!on_touch && down && views.bottom_shown && views.bottom.contains(mx, my) && views.bottom.w > 0)
            on_touch = true, touch_rect = views.bottom;
        bool touching = false;
        if (on_touch) {
            touching = true;
            int tx = 0, ty = 0;
            std::array<ntr::HudMove, 32> hud{};
            int hud_count = 0;
            if (wide_layer == 1 && wide_extra) {
                std::lock_guard<std::mutex> lock(shared.hud_mutex);
                hud = shared.hud;
                hud_count = shared.hud_count;
            }
            ntr::to_ds(touch_rect, wide_layer == 1 ? wide_extra : 0, mx, my, tx, ty, hud.data(), hud_count);
            shared.touch_x = tx;
            shared.touch_y = ty;
        }
        if (menu_tap > 0 && !menu_open) {  // a gamepad's Start: the stylus on the game's Menu button for a moment
            menu_tap--;
            touching = true;
            shared.touch_x = kMenuButtonX;
            shared.touch_y = kMenuButtonY;
        }
        shared.touching = touching;

#ifdef __ANDROID__
        if (!renderer) {  // (the game thread draws)
            SDL_Delay(2);
        } else {
        // The fallback: draw the newest frame (vsync paces this loop to the display).
        bool fresh = false;
        {
            std::lock_guard<std::mutex> lock(shared.frame_mutex);
            if (shared.frame_new) {
                pixels = shared.frame;
                shared.frame_new = false;
                fresh = true;
            }
        }
        if (fresh) SDL_UpdateTexture(texture, nullptr, pixels.data(), kW * int(sizeof(uint32_t)));
        SDL_SetTextureScaleMode(texture, settings.smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        const SDL_FRect top{0, 0, float(kW), float(kH)}, bottom{0, float(kH), float(kW), float(kH)};
        const SDL_FRect top_at{views.top.x, views.top.y, views.top.w, views.top.h};
        const SDL_FRect bottom_at{views.bottom.x, views.bottom.y, views.bottom.w, views.bottom.h};
        if (views.top_shown) SDL_RenderTexture(renderer, texture, &top, &top_at);
        if (views.bottom_shown) SDL_RenderTexture(renderer, texture, &bottom, &bottom_at);
        // Frames per second: the game's frames that reached the screen, counted over a second.
        if (fresh) fps_frames++;
        if (const uint64_t now = SDL_GetTicks(); now - fps_since >= 1000) {
            ntr::pad::game_fps10 = int(fps_frames * 10000 / (now - fps_since));
            fps_frames = 0;
            fps_since = now;
        }
        if (ntr::pad::fps.load()) {
            char text[16];
            std::snprintf(text, sizeof text, "%d.%d", ntr::pad::game_fps10.load() / 10, ntr::pad::game_fps10.load() % 10);
            const float k = std::max(1.0f, float(win_ph) / 360.0f);  // (8x8 text, scaled to the screen)
            SDL_SetRenderScale(renderer, k, k);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 160);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            const SDL_FRect box{2, 2, 8.0f * float(std::strlen(text)) + 4, 12};
            SDL_RenderFillRect(renderer, &box);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_RenderDebugText(renderer, 4, 4, text);
            SDL_SetRenderScale(renderer, 1, 1);
        }
        if (const std::string note = shared.current_note(); !note.empty()) {  // "Saved to slot 3"
            const float k = std::max(1.0f, float(win_ph) / 360.0f);
            const float tw = 8.0f * float(note.size()), lw = float(win_pw) / k, lh = float(win_ph) / k;
            SDL_SetRenderScale(renderer, k, k);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 192);
            const SDL_FRect box{(lw - tw) / 2 - 6, lh - 26, tw + 12, 16};
            SDL_RenderFillRect(renderer, &box);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
            SDL_RenderDebugText(renderer, (lw - tw) / 2, lh - 22, note.c_str());
            SDL_SetRenderScale(renderer, 1, 1);
        }
        {
            ph::AchievementToast toast;
            if (shared.achievements.active_toast(SDL_GetTicks(), toast)) {
                const float k = std::max(1.0f, float(win_ph) / 360.0f);
                const std::string line = "TROPHY: " + toast.title + " (+" + std::to_string(toast.points) + " pts)";
                const float tw = 8.0f * float(line.size()), lw = float(win_pw) / k;
                SDL_SetRenderScale(renderer, k, k);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, 22, 24, 34, 232);
                const SDL_FRect box{(lw - tw) / 2 - 8, 8, tw + 16, 18};
                SDL_RenderFillRect(renderer, &box);
                SDL_SetRenderDrawColor(renderer, 245, 197, 66, 255);
                SDL_RenderDebugText(renderer, (lw - tw) / 2, 13, line.c_str());
                SDL_SetRenderScale(renderer, 1, 1);
            }
        }
        SDL_RenderPresent(renderer);
        if (!fresh) SDL_Delay(1);
        }
#else
        (void)fps_since, (void)fps_frames;
        SDL_Delay(2);  // (the game thread draws; this loop only reads input)
#endif

        if (SDL_GetTicks() - last_flush > 2000) {
            flush_save();
            last_flush = SDL_GetTicks();
        }
        if (quit_deadline && (shared.resume_done.load() || SDL_GetTicks() > quit_deadline)) shared.quit = true;
    }

    shared.quit = true;
    SDL_WaitThread(thread, nullptr);
    ph::live_achievements.store(nullptr);
#ifdef __ANDROID__
    if (lifecycle_watch_registered) SDL_RemoveEventWatch(watch_android_lifecycle, &shared);
#endif
    flush_save();
    if (migration.slot) {  // (the other ROM's game, built for this; the ROM itself stays in rom\previous\)
        std::error_code mec;
        fs::remove_all(data_dir / "migrate", mec);
#ifndef __ANDROID__
        if (!testing)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, kTitle,
                                     "Migration finished. If you saved in the game, start it again and load your "
                                     "file from the title screen (Start game, not Continue).", window);
#endif
    }
    if (shared.started == -1) error_box(shared.start_error, window);
    if (!testing) save_settings(settings_path, settings);
    ntr::perf::flush();
    const int rc = shared.started == -1 ? 1 : shared.exit_code;
    if (rc != 0 && ntr::last_fatal()[0]) error_box(std::string("The game stopped: ") + ntr::last_fatal(), window);
    if (pad) SDL_CloseGamepad(pad);
    if (audio) SDL_DestroyAudioStream(audio);
#ifdef __ANDROID__
    if (texture) SDL_DestroyTexture(texture);
    if (renderer) SDL_DestroyRenderer(renderer);
#endif
    SDL_DestroyWindow(window);
    SDL_Quit();
    return rc;
}
