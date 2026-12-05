#include "menu.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "gl_present.hpp"

namespace ntr {
namespace {

// The Android menu's colours.
constexpr uint32_t kShade = 0x55000000, kPanel = 0xF0181820, kRow = 0xFF2A2A34, kRowOff = 0xFF202028,
                   kAccent = 0xFF8AB4FF, kWhite = 0xFFFFFFFF, kHint = 0xFF9090A0, kOff = 0xFF606068,
                   kEmpty = 0xFF121218, kGold = 0xFFF5C542, kGoldBg = 0xFF2D2514, kDanger = 0xFF9E3A3A;

std::vector<const AchievementView*> filtered_achievements(const AchievementsSnapshot& snap, int filter) {
    std::vector<const AchievementView*> out;
    out.reserve(snap.items.size());
    for (const auto& a : snap.items) {
        if (filter == 1 && !a.unlocked) continue;
        if (filter == 2 && a.unlocked) continue;
        out.push_back(&a);
    }
    return out;
}

// The Settings page shows one category at a time (kCategory, the line of chips at its top); the buttons at the end
// (Continue, Report a bug, Quit) are on every one.
enum RowId { kCategory, kScreen, kRenderer, kResolution, kTextures, kFixes, kFrameRate, kPicture, kHdText, kSubtitles, kSize, kWide, kFps, kFullscreen, kStick, kLanguage,
             kPadPlay, kPadMode, kPadLayout, kBindFace, kBindMove, kBindReset, kDev, kJump, kDebugView, kDebugSpeed, kDebugActions, kWarp, kWarpPlace, kContinue, kReport, kQuit, kRowCount };
constexpr int kScales[] = {2, 4, 6, 8};
constexpr int kWideModes[] = {0, 3, 1, 2};  // the Widescreen row: 4:3 (off), 16:10, 16:9, 21:9
constexpr int kUsaLanguages[] = {-1, 1, 2, 5};        // Auto, English, French, Spanish (AZEE)
constexpr int kEurLanguages[] = {-1, 1, 2, 3, 4, 5};  // Auto, English, French, German, Italian, Spanish (AZEP)
constexpr int kColumns = 4;  // of the save state slots
constexpr int kCategories = 5;
const char* const kCategoryNames[kCategories] = {"Display", "Graphics", "Game", "Buttons", "Dev"};
constexpr int kButtonsCategory = 3, kDevCategory = 4;
constexpr int kBindHelpLines = ntr::kDsButtons / 2;  // (the Buttons category's list of bindings: two DS buttons a line)

// The category a Settings row is in (-1: on every one).
int row_category(int row) {
    switch (row) {
        case kScreen: case kPicture: case kHdText: case kSubtitles: case kSize: case kFps: case kFullscreen: return 0;
        case kRenderer: case kResolution: case kTextures: case kFixes: case kFrameRate: case kWide: return 1;
        case kStick: case kLanguage: return 2;
        case kPadPlay: case kPadMode: case kPadLayout: case kBindFace: case kBindMove: case kBindReset: return kButtonsCategory;
        case kDev: case kJump: case kDebugView: case kDebugSpeed: case kDebugActions: case kWarp: case kWarpPlace: return kDevCategory;
        default: return -1;
    }
}
// (The test state library, kJump, only with the developer flag: players never see it.)
bool row_shown(int row, int category, bool dev) {
    if ((row == kJump || row == kDebugView || row == kDebugSpeed || row == kDebugActions || row == kWarp || row == kWarpPlace) && !dev)
        return false;
    const int c = row_category(row);
    return c < 0 || c == category;
}

// The Game category's list of the gamepad's buttons (beside the left stick's row).
const char* const kPadHelp[] = {
    "Gamepad: Start = the game's Menu button",
    "Select + Start = this menu",
    "L3 = swap screens, R3 = blow (mic)",
    "In this menu: D-pad, A choose, B close,",
    "L / R category, Select = next page",
};

}  // namespace

ntr::Rect Menu::panel(float win_w, float win_h, float ui) {
    const float w = std::min(win_w, std::max(420.0f * ui, win_w * 0.42f));
    return {win_w - w, 0, w, win_h};
}

Menu::Geometry Menu::geometry(const MenuState& s, float win_w, float win_h, float ui, int category, int capture,
                              int focus) {
    Geometry g;
    g.panel = panel(win_w, win_h, ui);
    const ntr::Rect& p = g.panel;
    const float pad = 16 * ui, text = 16 * ui, chip_h = 36 * ui, gap = 6 * ui;
    float y = pad + text * 2.2f;
    const float half = (p.w - 2 * pad - gap) / 2;
    const float third = (p.w - 2 * pad - 2 * gap) / 3;
    g.tabs = {
        ntr::Rect{p.x + pad, y, third, chip_h},
        ntr::Rect{p.x + pad + third + gap, y, third, chip_h},
        ntr::Rect{p.x + pad + 2 * (third + gap), y, third, chip_h},
    };
    y += chip_h + 18 * ui;

    // Settings: each row's label over its line of chips.
    std::vector<Row>& r = g.rows;
    r.resize(kRowCount);
    r[kCategory] = {"", {kCategoryNames, kCategoryNames + kCategories}, category, std::vector<bool>(kCategories, true), {}, {}};
    r[kScreen] = {"Screen", {"Touch", "Top", "Both"}, int(s.layout), {true, true, true}, {}, {}};
    r[kRenderer] = {"Renderer", {"Software", "GPU", "Compute"}, !s.gpu ? 0 : s.compute ? 2 : 1,
                    {true, !s.gpu_failed, !s.gpu_failed}, {}, {}};
    {
        int chosen = 0;
        for (int i = 0; i < 4; i++)
            if (s.gpu && kScales[i] == s.scale) chosen = i + 1;
        r[kResolution] = {"Resolution", {"1x", "2x", "4x", "6x", "8x"}, chosen, {!s.gpu, s.gpu, s.gpu, s.gpu, s.gpu}, {}, {}};
    }
    const bool gl = s.gpu && !s.compute;  // texture filtering is only implemented by the classic OpenGL renderer
    r[kTextures] = {"3D textures (GPU)", {"Pixels", "Smooth", "Sharp", "xBR"}, gl ? s.textures : 0, {true, gl, gl, gl}, {}, {}};
    // (Seams: the GPU renderer's better polygons. Warp: textures the DS bends with the view, cut into a grid.)
    r[kFixes] = {"3D fixes", {"Off", "Seams", "Warp", "Both"}, s.gpu ? s.fixes : s.fixes & 2, {true, s.gpu, true, s.gpu}, {}, {}};
    // 3D at 60 fps: the game draws its 3D at 30, and each new scene is first shown blended with the one before
    // (VideoSettings::interpolate). A test, off by default; the hint line says what it costs.
    r[kFrameRate] = {"3D frame rate (test)", {"30 fps", "60 fps"}, s.interp ? 1 : 0, {true, true}, {}, {}};
    r[kPicture] = {"Picture", {"Sharp", "Smooth"}, s.smooth ? 1 : 0, {true, true}, {}, {}};
    r[kHdText] = {"HD text", {"Off", "On"}, s.hd_text ? 1 : 0, {true, true}, {}, {}};
    r[kSubtitles] = {"Top text on touch", {"Off", "On"}, s.subtitles ? 1 : 0, {true, true}, {}, {}};
    r[kSize] = {"Picture size", {"Fit", "Stretch"}, s.stretch ? 1 : 0, {true, true}, {}, {}};
    {
        int chosen = 0;
        for (int i = 1; i < 4; i++)
            if (s.wide && s.gpu && kWideModes[i] == s.wide_mode) chosen = i;
        r[kWide] = {"Widescreen", {"4:3", "16:10", "16:9", "21:9"}, chosen, {true, s.gpu, s.gpu, s.gpu}, {}, {}};
    }
    r[kFps] = {"FPS counter", {"Off", "Top L", "Top R", "Bot L", "Bot R"}, s.fps ? s.fps_corner + 1 : 0,
               {true, true, true, true, true}, {}, {}};
    r[kFullscreen] = {"Fullscreen", {"Off", "On"}, s.fullscreen ? 1 : 0, {true, true}, {}, {}};
    r[kStick] = {"Gamepad's left stick", {"D-pad", "Analog"}, s.stick ? 1 : 0, {true, true}, {}, {}};
    {
        const int* codes = s.europe ? kEurLanguages : kUsaLanguages;
        const int count = s.europe ? 6 : 4;
        int chosen = -1;
        for (int i = 0; i < count; i++)
            if (codes[i] == s.language) chosen = i;
        if (s.europe)
            r[kLanguage] = {"Language (restart)", {"Auto", "EN", "FR", "DE", "IT", "ES"}, chosen,
                            {true, true, true, true, true, true}, {}, {}};
        else
            r[kLanguage] = {"Language (restart)", {"Auto", "EN", "FR", "ES"}, chosen,
                            {true, true, true, true}, {}, {}};
    }
    // The pad editor: a preset, or one DS button at a time (choose it, then press the gamepad button or key it becomes).
    // Button actions: Link's sword, roll and talk on the buttons (ph_actions.hpp); a patched ROM has its own.
    r[kPadPlay] = {"Button actions (sword, roll, talk)", {"Off", "On"}, s.pad_play && !s.rom_patched ? 1 : 0,
                   {true, !s.rom_patched}, {}, {}};
    r[kPadMode] = {"Controls", {"Auto", "Controller", "Touch"}, s.pad_mode, {true, true, true}, {}, {}};
    r[kPadLayout] = {"Gamepad layout", {"Nintendo", "Xbox", "Custom"}, int(pad_layout(s.buttons)), {true, true, false}, {}, {}};
    {
        const int lit = capture >= 0 ? capture : focus;  // (the chip waiting for its button, else the chosen one)
        r[kBindFace] = {"Change a button, then press the new one", {"A", "B", "X", "Y", "L", "R"},
                        lit >= 0 && lit < 6 ? lit : -1, std::vector<bool>(6, true), {}, {}};
        r[kBindMove] = {"", {"Start", "Select", "Up", "Down", "Left", "Right"}, lit >= 6 ? lit - 6 : -1,
                        std::vector<bool>(6, true), {}, {}};
    }
    r[kBindReset] = {"", {"Reset all buttons and keys"}, -1, {true}, {}, {}};
    // Developer options, for testing only (the hint line below says so): no 60 fps limit, as --unpaced.
    r[kDev] = {"Developer (testing only)", {"60 fps", "Unpaced"}, s.unpaced ? 1 : 0, {true, true}, {}, {}};
    // Developer only: jump to a test state (teststates/ in the data folder): previous, the chosen one, next, load it.
    {
        const int n = int(s.test_states.size());
        const int at = n ? std::clamp(s.test_state, 0, n - 1) : 0;
        const std::string name = n ? s.test_states[size_t(at)] + " (" + std::to_string(at + 1) + "/" + std::to_string(n) + ")"
                                   : std::string("No states in teststates/");
        r[kJump] = {"Jump to (test states)", {"<", name, ">", "Load"}, -1, {n > 1, n > 0, n > 1, n > 0}, {}, {}};
    }
    // Developer only: debug. The overlay (live info), the speed, a pause (F10 pause / run, F7 one frame: the menu
    // closes, as it is drawn by the paused game thread), and a debug state slot, a bug report and the log.
    r[kDebugView] = {"Debug overlay", {"Off", "On", "Pause"}, s.debug_hold ? 2 : s.debug_overlay ? 1 : 0, {true, true, true}, {}, {}};
    r[kDebugSpeed] = {"Game speed", {"1x", "2x", "4x", "Max"}, s.debug_speed, {true, true, true, true}, {}, {}};
    r[kDebugActions] = {"", {"Debug save", "Debug load", "Bug report", "Open log"}, -1, {true, true, true, true}, {}, {}};
    // Developer only: warp. The course (previous, its name, next), then arm / cancel; the map and entrance in it. Armed,
    // the next exit Link takes (a door, stairs, a map's edge) leads there instead.
    {
        const int n = int(s.warp_courses.size());
        const int at = n ? std::clamp(s.warp_course, 0, n - 1) : 0;
        const std::string name = n ? std::to_string(at) + " " + s.warp_courses[size_t(at)] : std::string("No courses");
        r[kWarp] = {s.warp_armed ? "Warp to (armed: take any exit)" : "Warp to (at the next exit)",
                    {"<", name, ">", s.warp_armed ? "Cancel" : "Arm"}, s.warp_armed ? 3 : -1, {n > 1, false, n > 1, n > 0}, {}, {}};
        r[kWarpPlace] = {"", {"Map -", "Map " + std::to_string(s.warp_map), "Map +", "Entr. -",
                              "Entrance " + std::to_string(s.warp_entrance), "Entr. +"},
                         -1, {true, false, true, true, false, true}, {}, {}};
    }
    r[kContinue] = {"", {s.resume_time.empty() ? std::string("Continue: nothing yet") : "Continue from " + s.resume_time},
                    -1, {!s.resume_time.empty()}, {}, {}};
    r[kReport] = {"", {"Report a bug"}, -1, {true}, {}, {}};
    r[kQuit] = {"", {"Quit the game"}, -1, {true}, {}, {}};
    // Each row's label over its chips, or (when that does not fit the window) beside them.
    // Only the chosen category's rows (and the ones on every category) are laid out; the others have no chips.
    const float help_h = category == 2 ? float(std::size(kPadHelp)) * 18 * ui + 10 * ui
                       : category == kButtonsCategory ? float(kBindHelpLines) * 18 * ui + 10 * ui : 0;
    float stacked = y + help_h;
    for (int i = 0; i < kRowCount; i++)
        if (row_shown(i, category, s.dev)) stacked += (r[size_t(i)].label.empty() ? 0 : text + 8 * ui) + chip_h + 14 * ui;
    const bool beside = stacked > win_h - pad - 10 * ui * 1.5f;
    const float label_w = beside ? (p.w - 2 * pad) * 0.36f : 0;
    float ry = y;
    for (int i = 0; i < kRowCount; i++) {
        Row& row = r[size_t(i)];
        if (!row_shown(i, category, s.dev)) {
            row.label.clear();
            continue;
        }
        if (i == kContinue && help_h > 0) {  // the gamepad's buttons, under the Game category's rows
            g.help_y = ry;
            ry += help_h;
        }
        float cx = p.x + pad, cwidth = p.w - 2 * pad;
        if (!row.label.empty()) {
            if (beside) {
                row.label_at = {cx, ry + (chip_h - text) / 2, label_w - gap, text};
                cx += label_w, cwidth -= label_w;
            } else {
                row.label_at = {cx, ry, cwidth, text};
                ry += text + 8 * ui;
            }
        }
        const int n = int(row.choices.size());
        const float cw = (cwidth - gap * float(n - 1)) / float(n);
        for (int i = 0; i < n; i++) row.chips.push_back({cx + float(i) * (cw + gap), ry, cw, chip_h});
        ry += chip_h + (beside ? 8 : 14) * ui;
        if (i == kCategory) ry += 4 * ui;  // (a little room under the categories)
    }

    // Save states: a grid of cards (the picture, then the slot's number and time), then Save and Load.
    const float cw = (p.w - 2 * pad - gap * float(kColumns - 1)) / float(kColumns);
    const float th = cw * 0.75f, label = 10 * ui, ch = th + label + 10 * ui;
    for (int i = 0; i < kStateSlots; i++) {
        const float cx = p.x + pad + float(i % kColumns) * (cw + gap), cy = y + float(i / kColumns) * (ch + gap);
        g.cards[size_t(i)] = {cx, cy, cw, ch};
        g.thumbs[size_t(i)] = {cx + 2 * ui, cy + 2 * ui, cw - 4 * ui, th - 4 * ui};
    }
    const float by = y + float((kStateSlots + kColumns - 1) / kColumns) * (ch + gap) + 12 * ui;
    g.buttons = {ntr::Rect{p.x + pad, by, half, chip_h + 6 * ui}, ntr::Rect{p.x + pad + half + gap, by, half, chip_h + 6 * ui}};

    // Achievements page layout: summary header, filter chips, scrollable card list, bottom nav/reset bar
    const float ach_filter_y = y + 48 * ui;
    const float f_h = 30 * ui;
    g.ach_filters = {
        ntr::Rect{p.x + pad, ach_filter_y, third, f_h},
        ntr::Rect{p.x + pad + third + gap, ach_filter_y, third, f_h},
        ntr::Rect{p.x + pad + 2 * (third + gap), ach_filter_y, third, f_h},
    };
    const float list_top = ach_filter_y + f_h + 10 * ui;
    const float footer_h = 34 * ui + 24 * ui;
    const float list_h = std::max(80 * ui, win_h - pad - footer_h - list_top);
    g.ach_list = {p.x + pad, list_top, p.w - 2 * pad, list_h};
    const float nav_y = list_top + list_h + 8 * ui;
    g.ach_buttons = {
        ntr::Rect{p.x + pad, nav_y, third, 30 * ui},
        ntr::Rect{p.x + pad + third + gap, nav_y, third, 30 * ui},
        ntr::Rect{p.x + pad + 2 * (third + gap), nav_y, third, 30 * ui},
    };
    return g;
}

MenuResult Menu::choose(int row, int choice, MenuState& s) {
    switch (row) {
        case kScreen: s.layout = ntr::Layout(choice); break;
        case kRenderer:
            if (choice >= 1 && s.gpu_failed) return MenuResult::None;
            s.gpu = choice >= 1;
            s.compute = choice == 2;
            break;
        case kResolution:
            if (!s.gpu || choice == 0) return MenuResult::None;  // (1x is the software renderer's)
            s.scale = kScales[choice - 1];
            break;
        case kTextures:
            if (choice != 0 && (!s.gpu || s.compute)) return MenuResult::None;
            s.textures = choice;
            break;
        case kFixes:
            if ((choice & 1) && !s.gpu) return MenuResult::None;
            s.fixes = choice;
            break;
        case kFrameRate: s.interp = choice == 1; break;
        case kPicture: s.smooth = choice == 1; break;
        case kHdText: s.hd_text = choice == 1; break;
        case kSubtitles: s.subtitles = choice == 1; break;
        case kSize: s.stretch = choice == 1; break;
        case kWide:
            if (choice != 0 && !s.gpu) return MenuResult::None;
            s.wide = choice != 0;
            if (s.wide) s.wide_mode = kWideModes[choice];
            break;
        case kFps:
            s.fps = choice != 0;
            if (choice) s.fps_corner = choice - 1;
            break;
        case kFullscreen: s.fullscreen = choice == 1; break;
        case kStick: s.stick = choice == 1; break;
        case kLanguage: s.language = (s.europe ? kEurLanguages : kUsaLanguages)[choice]; break;
        case kPadPlay:
            if (choice == 1 && s.rom_patched) return MenuResult::None;
            s.pad_play = choice == 1;
            break;
        case kPadMode: s.pad_mode = choice; break;
        case kPadLayout:
            if (choice == 0) s.buttons.pad = ntr::nintendo_button_map().pad;
            else if (choice == 1) s.buttons.pad = ntr::xbox_button_map().pad;
            else return MenuResult::None;  // ("Custom" only shows the map is neither)
            break;
        case kBindReset: s.buttons = ntr::default_button_map(); break;
        case kDev: s.unpaced = choice == 1; break;
        case kJump: {
            const int n = int(s.test_states.size());
            if (n == 0) return MenuResult::None;
            if (choice == 0 || choice == 2) {
                s.test_state = (std::clamp(s.test_state, 0, n - 1) + (choice == 0 ? n - 1 : 1)) % n;
                break;
            }
            return MenuResult::LoadTestState;  // (the name or Load)
        }
        case kWarp: {
            const int n = int(s.warp_courses.size());
            if (n == 0) return MenuResult::None;
            if (choice == 0 || choice == 2) {
                s.warp_course = (std::clamp(s.warp_course, 0, n - 1) + (choice == 0 ? n - 1 : 1)) % n;
                s.warp_map = s.warp_entrance = 0;
                break;
            }
            if (choice == 3) return s.warp_armed ? MenuResult::WarpCancel : MenuResult::WarpArm;
            return MenuResult::None;
        }
        case kWarpPlace:
            if (choice == 0) s.warp_map = (s.warp_map + 255) % 256;
            if (choice == 2) s.warp_map = (s.warp_map + 1) % 256;
            if (choice == 3) s.warp_entrance = (s.warp_entrance + 255) % 256;
            if (choice == 5) s.warp_entrance = (s.warp_entrance + 1) % 256;
            break;
        case kDebugView:
            s.debug_overlay = choice >= 1;
            s.debug_hold = choice == 2;
            break;
        case kDebugSpeed: s.debug_speed = choice; break;
        case kDebugActions:
            return choice == 0 ? MenuResult::DebugSave : choice == 1 ? MenuResult::DebugLoad
                 : choice == 2 ? MenuResult::ReportBug : MenuResult::OpenLog;
        case kContinue: return s.resume_time.empty() ? MenuResult::None : MenuResult::Continue;
        case kReport: return MenuResult::ReportBug;
        case kQuit: return MenuResult::Quit;
        default: return MenuResult::None;
    }
    return MenuResult::Changed;
}

MenuResult Menu::key(SDL_Scancode key, MenuState& s) {
    if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_F1) {
        open = false;
        return MenuResult::None;
    }
    if (key == SDL_SCANCODE_TAB) {
        page = (page + 1) % 3;
        ach_reset_confirm = false;
        return MenuResult::None;
    }
    if (page == 2) {
        if (s.achievements.total_count == 0) return MenuResult::None;  // ("Coming soon")
        const auto items = filtered_achievements(s.achievements, ach_filter);
        const int max_scroll = std::max(0, int(items.size()) - 1);
        if (key == SDL_SCANCODE_UP) ach_scroll = std::max(0, ach_scroll - 1);
        else if (key == SDL_SCANCODE_DOWN) ach_scroll = std::min(max_scroll, ach_scroll + 1);
        else if (key == SDL_SCANCODE_PAGEUP) ach_scroll = std::max(0, ach_scroll - 6);
        else if (key == SDL_SCANCODE_PAGEDOWN) ach_scroll = std::min(max_scroll, ach_scroll + 6);
        else if (key == SDL_SCANCODE_LEFT) { ach_filter = (ach_filter + 2) % 3; ach_scroll = 0; ach_reset_confirm = false; }
        else if (key == SDL_SCANCODE_RIGHT) { ach_filter = (ach_filter + 1) % 3; ach_scroll = 0; ach_reset_confirm = false; }
        return MenuResult::None;
    }
    if (page == 1) {  // arrows choose the slot; S saves to it, L (or Enter) loads it
        const int i = s.slot - 1;
        int to = i;
        if (key == SDL_SCANCODE_LEFT) to = (i + kStateSlots - 1) % kStateSlots;
        if (key == SDL_SCANCODE_RIGHT) to = (i + 1) % kStateSlots;
        if (key == SDL_SCANCODE_UP) to = (i + kStateSlots - kColumns) % kStateSlots;
        if (key == SDL_SCANCODE_DOWN) to = (i + kColumns) % kStateSlots;
        if (to != i) {
            s.slot = to + 1;
            return MenuResult::Changed;
        }
        if (key == SDL_SCANCODE_S) return MenuResult::SaveState;
        if ((key == SDL_SCANCODE_L || key == SDL_SCANCODE_RETURN) && !s.slot_time[size_t(i)].empty())
            return MenuResult::LoadState;
        return MenuResult::None;
    }
    // Page Up / Page Down (a gamepad's L / R): the previous / next category.
    if (key == SDL_SCANCODE_PAGEUP || key == SDL_SCANCODE_PAGEDOWN) {
        category = (category + (key == SDL_SCANCODE_PAGEUP ? kCategories - 1 : 1)) % kCategories;
        selected = kCategory;
        return MenuResult::None;
    }
    if (!row_shown(selected, category, s.dev)) selected = kCategory;
    const std::vector<Row> r = geometry(s, 1000, 1000, 1, category).rows;  // (choices only: the geometry does not matter)
    if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN) {  // the next row shown, that way
        const int dir = key == SDL_SCANCODE_UP ? kRowCount - 1 : 1;
        do selected = (selected + dir) % kRowCount;
        while (!row_shown(selected, category, s.dev));
    }
    if (selected == kCategory) {  // the categories: Left / Right (or Enter) choose one
        const int dir = key == SDL_SCANCODE_LEFT ? -1
                      : key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE ? 1 : 0;
        if (dir) category = (category + dir + kCategories) % kCategories;
        return MenuResult::None;
    }
    if (selected == kBindFace || selected == kBindMove) {  // a DS button: Left / Right choose it, Enter waits for its new one
        const int first = selected == kBindFace ? 0 : 6;
        if (bind_focus < first || bind_focus >= first + 6) bind_focus = first;
        if (key == SDL_SCANCODE_LEFT) bind_focus = first + (bind_focus - first + 5) % 6;
        if (key == SDL_SCANCODE_RIGHT) bind_focus = first + (bind_focus - first + 1) % 6;
        if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE) capture = bind_focus;
        return MenuResult::None;
    }
    const Row& row = r[size_t(selected)];
    const int n = int(row.choices.size());
    auto step = [&](int dir) {
        for (int i = 1; i < n; i++) {  // the next enabled choice that way
            const int c = (std::max(row.chosen, 0) + dir * i + n * 4) % n;
            if (row.enabled[size_t(c)]) return choose(selected, c, s);
        }
        return MenuResult::None;
    };
    if (key == SDL_SCANCODE_LEFT) return step(-1);
    if (key == SDL_SCANCODE_RIGHT) return step(1);
    if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE) {
        if (selected == kQuit || selected == kContinue || selected == kReport || selected == kBindReset)
            return choose(selected, 0, s);  // (buttons)
        return step(1);
    }
    return MenuResult::None;
}

MenuResult Menu::bind_input(int pad, int scancode, MenuState& s) {
    if (capture < 0) return MenuResult::None;
    if (pad < 0 && (scancode == SDL_SCANCODE_ESCAPE || scancode == SDL_SCANCODE_F1)) {
        capture = -1;
        return MenuResult::None;
    }
    if (pad >= 0 ? !bind_pad(s.buttons, capture, pad) : !bind_key(s.buttons, capture, scancode))
        return MenuResult::None;  // (a reserved button: still waiting)
    capture = -1;
    return MenuResult::Changed;
}

void Menu::wheel(float delta_y, const MenuState& s) {
    if (!open || page != 2) return;
    const auto items = filtered_achievements(s.achievements, ach_filter);
    const int max_scroll = std::max(0, int(items.size()) - 1);
    const int step = delta_y > 0 ? -3 : (delta_y < 0 ? 3 : 0);
    ach_scroll = std::clamp(ach_scroll + step, 0, max_scroll);
}

MenuResult Menu::click(float x, float y, float win_w, float win_h, float ui, MenuState& s) {
    const Geometry g = geometry(s, win_w, win_h, ui, category);
    if (!g.panel.contains(x, y)) {
        open = false;
        ach_reset_confirm = false;
        return MenuResult::None;
    }
    for (int t = 0; t < 3; t++)
        if (g.tabs[size_t(t)].contains(x, y)) {
            page = t;
            ach_reset_confirm = false;
            return MenuResult::None;
        }
    if (page == 2) {
        if (s.achievements.total_count == 0) return MenuResult::None;  // ("Coming soon")
        for (int f = 0; f < 3; f++) {
            if (g.ach_filters[size_t(f)].contains(x, y)) {
                ach_filter = f;
                ach_scroll = 0;
                ach_reset_confirm = false;
                return MenuResult::None;
            }
        }
        const auto items = filtered_achievements(s.achievements, ach_filter);
        const int max_scroll = std::max(0, int(items.size()) - 1);
        if (g.ach_buttons[0].contains(x, y)) {
            ach_scroll = std::max(0, ach_scroll - 5);
            ach_reset_confirm = false;
            return MenuResult::None;
        }
        if (g.ach_buttons[1].contains(x, y)) {
            ach_scroll = std::min(max_scroll, ach_scroll + 5);
            ach_reset_confirm = false;
            return MenuResult::None;
        }
        if (g.ach_buttons[2].contains(x, y)) {
            if (!ach_reset_confirm) {
                ach_reset_confirm = true;
                return MenuResult::None;
            }
            ach_reset_confirm = false;
            ach_scroll = 0;
            return MenuResult::ResetAchievements;
        }
        ach_reset_confirm = false;
        return MenuResult::None;
    }
    if (page == 1) {
        for (int i = 0; i < kStateSlots; i++)
            if (g.cards[size_t(i)].contains(x, y)) {
                s.slot = i + 1;
                return MenuResult::Changed;
            }
        if (g.buttons[0].contains(x, y)) return MenuResult::SaveState;
        if (g.buttons[1].contains(x, y) && !s.slot_time[size_t(s.slot - 1)].empty()) return MenuResult::LoadState;
        return MenuResult::None;
    }
    for (size_t i = 0; i < g.rows.size(); i++)
        for (size_t c = 0; c < g.rows[i].chips.size(); c++)
            if (g.rows[i].chips[c].contains(x, y) && g.rows[i].enabled[c]) {
                selected = int(i);
                if (i == kCategory) {  // (a category: no setting changes)
                    category = int(c);
                    capture = -1;
                    return MenuResult::None;
                }
                if (i == kBindFace || i == kBindMove) {  // a DS button: now waiting for its new gamepad button or key
                    bind_focus = capture = int(c) + (i == kBindMove ? 6 : 0);
                    return MenuResult::None;
                }
                return choose(int(i), int(c), s);
            }
    return MenuResult::None;
}

namespace {
void chip(ntr::GlPresenter& gl, const ntr::Rect& b, const std::string& t, bool chosen, bool on, float text, float ui) {
    gl.fill(b, chosen ? kAccent : on ? kRow : kRowOff);
    const float size = std::min(text, (b.w - 8 * ui) / float(std::max<size_t>(t.size(), 1)));
    gl.text(b.x + (b.w - size * float(t.size())) / 2, b.y + (b.h - size) / 2, size, t,
            chosen ? 0xFF000000 : on ? kWhite : kOff);
}
}  // namespace

void Menu::draw_panel(ntr::GlPresenter& gl, const MenuState& s, float win_w, float win_h, float ui, float fps) const {
    const Geometry g = geometry(s, win_w, win_h, ui, category, capture,
                                selected == kBindFace || selected == kBindMove ? bind_focus : -1);
    const ntr::Rect& p = g.panel;
    const float pad = 16 * ui, text = 16 * ui;
    gl.fill({0, 0, win_w, win_h}, kShade);
    gl.fill(p, kPanel);
    gl.text(p.x + pad, pad, text * 1.4f, "Menu", kWhite);
#ifdef PH_BUILD_LABEL
    gl.text(p.x + pad + text * 1.4f * 5, pad + text * 0.3f, 8 * ui * 1.5f, PH_BUILD_LABEL, kHint);  // version (commit)
#endif
    char rate[32];
    std::snprintf(rate, sizeof rate, "%.1f fps", double(fps));
    const float small = 8 * ui * 1.5f;
    gl.text(p.x + p.w - pad - small * float(std::string(rate).size()), pad + text * 0.3f, small, rate, kHint);
    chip(gl, g.tabs[0], "Settings", page == 0, true, text, ui);
    chip(gl, g.tabs[1], "States", page == 1, true, text, ui);
    chip(gl, g.tabs[2], "Trophies", page == 2, true, text, ui);

    if (page == 2) {
        const auto& snap = s.achievements;
        if (snap.total_count == 0) {  // a game without achievements (yet)
            const float y0 = g.tabs[0].y + g.tabs[0].h + 40 * ui;
            const char* line = "Achievements for this game are on the way.";
            gl.text(p.x + pad, y0, text * 1.2f, "Coming soon", kGold);
            gl.text(p.x + pad, y0 + text * 2.2f, std::min(11 * ui, (p.w - 2 * pad) / float(std::strlen(line))), line, kHint);
            gl.text(p.x + pad, win_h - pad - small, small, "Tab: page.", kHint);
            return;
        }
        const float sum_y = g.tabs[0].y + g.tabs[0].h + 14 * ui;
        const int pct = snap.total_count > 0 ? (snap.unlocked_count * 100 / snap.total_count) : 0;
        char hdr[96];
        std::snprintf(hdr, sizeof hdr, "%d / %d unlocked  |  %d / %d pts (%d%%)",
                      snap.unlocked_count, snap.total_count, snap.unlocked_points, snap.total_points, pct);
        const float hdr_sz = std::min(13 * ui, (p.w - 2 * pad) / float(std::max<size_t>(1, std::strlen(hdr))));
        gl.text(p.x + pad, sum_y, hdr_sz, hdr, kGold);
        // Progress bar
        const ntr::Rect bar{p.x + pad, sum_y + hdr_sz + 8 * ui, p.w - 2 * pad, 8 * ui};
        gl.fill(bar, kRowOff);
        if (snap.total_count > 0 && snap.unlocked_count > 0) {
            const float frac = float(snap.unlocked_count) / float(snap.total_count);
            gl.fill({bar.x, bar.y, bar.w * frac, bar.h}, kGold);
        }

        const int locked_cnt = std::max(0, snap.total_count - snap.unlocked_count);
        chip(gl, g.ach_filters[0], "All (" + std::to_string(snap.total_count) + ")", ach_filter == 0, true, 12 * ui, ui);
        chip(gl, g.ach_filters[1], "Done (" + std::to_string(snap.unlocked_count) + ")", ach_filter == 1, true, 12 * ui, ui);
        chip(gl, g.ach_filters[2], "Left (" + std::to_string(locked_cnt) + ")", ach_filter == 2, true, 12 * ui, ui);

        const auto items = filtered_achievements(snap, ach_filter);
        const float card_h = 54 * ui;
        const float card_gap = 6 * ui;
        const int visible = std::max(1, int((g.ach_list.h + card_gap) / (card_h + card_gap)));
        const int max_scroll = std::max(0, int(items.size()) - visible);
        const int start = std::clamp(ach_scroll, 0, max_scroll);

        if (items.empty()) {
            const char* empty_msg = ach_filter == 1 ? "No achievements unlocked yet." : "All achievements unlocked!";
            gl.text(g.ach_list.x + 8 * ui, g.ach_list.y + 16 * ui, 12 * ui, empty_msg, kHint);
        } else {
            for (int i = 0; i < visible && start + i < int(items.size()); i++) {
                const AchievementView& a = *items[size_t(start + i)];
                const ntr::Rect card{g.ach_list.x, g.ach_list.y + float(i) * (card_h + card_gap), g.ach_list.w, card_h};
                gl.fill(card, a.unlocked ? kGoldBg : kRowOff);
                // Left accent stripe
                gl.fill({card.x, card.y, 4 * ui, card.h}, a.unlocked ? kGold : kOff);

                const float tx = card.x + 10 * ui;
                const float inner_w = card.w - 18 * ui;
                const std::string pts_str = "+" + std::to_string(a.points) + " pts";
                const float pts_sz = 10 * ui;
                const float pts_w = pts_sz * float(pts_str.size());
                const std::string title_line = std::string(a.unlocked ? "[*] " : "[ ] ") + a.title;
                const float title_max_w = std::max(60 * ui, inner_w - pts_w - 8 * ui);
                const float title_sz = std::min(12 * ui, title_max_w / float(std::max<size_t>(1, title_line.size())));
                gl.text(tx, card.y + 7 * ui, title_sz, title_line, a.unlocked ? kGold : kWhite);
                gl.text(card.x + card.w - 8 * ui - pts_w, card.y + 8 * ui, pts_sz, pts_str, a.unlocked ? kGold : kHint);

                std::string desc = a.description;
                if (a.progress_max > 0) {
                    desc += " (" + std::to_string(a.progress_cur) + "/" + std::to_string(a.progress_max) + ")";
                }
                const float desc_sz = 9.5f * ui;
                const size_t max_chars = size_t(std::max(18.0f, inner_w / desc_sz));
                if (desc.size() > max_chars && max_chars > 4) desc = desc.substr(0, max_chars - 3) + "...";
                const float desc_draw = std::min(desc_sz, inner_w / float(std::max<size_t>(1, desc.size())));
                gl.text(tx, card.y + 24 * ui, desc_draw, desc, a.unlocked ? kWhite : kHint);

                if (a.progress_max > 0) {
                    const ntr::Rect pbar{tx, card.y + card.h - 10 * ui, inner_w, 4 * ui};
                    gl.fill(pbar, 0xFF14141C);
                    if (a.progress_cur > 0) {
                        const float f = std::clamp(float(a.progress_cur) / float(a.progress_max), 0.0f, 1.0f);
                        gl.fill({pbar.x, pbar.y, pbar.w * f, pbar.h}, a.unlocked ? kGold : kAccent);
                    }
                }
            }
        }

        chip(gl, g.ach_buttons[0], "Prev", false, start > 0, 12 * ui, ui);
        chip(gl, g.ach_buttons[1], "Next", false, start < max_scroll, 12 * ui, ui);
        if (ach_reset_confirm) {
            gl.fill(g.ach_buttons[2], kDanger);
            const std::string lbl = "Confirm?";
            const float sz = std::min(12 * ui, (g.ach_buttons[2].w - 8 * ui) / float(lbl.size()));
            gl.text(g.ach_buttons[2].x + (g.ach_buttons[2].w - sz * float(lbl.size())) / 2,
                    g.ach_buttons[2].y + (g.ach_buttons[2].h - sz) / 2, sz, lbl, kWhite);
        } else {
            chip(gl, g.ach_buttons[2], "Reset", false, snap.unlocked_count > 0, 12 * ui, ui);
        }
        gl.text(p.x + pad, win_h - pad - small, small, "Arrows/Wheel: scroll. Left/Right: filter. Tab: page.", kHint);
        return;
    }

    if (page == 1) {
        const float label = 10 * ui;
        for (int i = 0; i < kStateSlots; i++) {
            const ntr::Rect& c = g.cards[size_t(i)];
            const std::string& when = s.slot_time[size_t(i)];
            if (i + 1 == s.slot) gl.fill(c, kAccent);  // the chosen slot: framed
            const ntr::Rect& t = g.thumbs[size_t(i)];
            gl.fill(t, when.empty() ? kEmpty : kRow);  // (the picture is drawn over this, see draw())
            if (i + 1 != s.slot) gl.fill({c.x, t.y + t.h + 2 * ui, c.w, c.h - t.h - 4 * ui}, kRowOff);
            std::string name = std::to_string(i + 1) + (when.empty() ? " empty" : " " + when);
            const float size = std::min(label, (c.w - 6 * ui) / float(name.size()));
            gl.text(c.x + 3 * ui, t.y + t.h + 4 * ui, size, name, i + 1 == s.slot ? 0xFF000000 : when.empty() ? kOff : kWhite);
        }
        const bool used = !s.slot_time[size_t(s.slot - 1)].empty();
        chip(gl, g.buttons[0], "Save to " + std::to_string(s.slot), false, true, text, ui);
        chip(gl, g.buttons[1], "Load " + std::to_string(s.slot), false, used, text, ui);
        gl.text(p.x + pad, win_h - pad - small * 2.6f, small, "Arrows: slot. S: save. L or Enter: load.", kHint);
        gl.text(p.x + pad, win_h - pad - small, small, "F5 saves, F8 loads (menu closed). Tab: page.", kHint);
        return;
    }

    for (size_t i = 0; i < g.rows.size(); i++) {
        const Row& row = g.rows[i];
        if (!row.label.empty()) {  // (beside its chips: as large as its room allows)
            const float size = std::min(text, row.label_at.w / float(row.label.size()));
            gl.text(row.label_at.x, row.label_at.y + (text - size) / 2, size, row.label, kAccent);
        }
        if (int(i) == selected && !row.chips.empty()) {  // the keyboard's place: a bar beside the row's chips
            const ntr::Rect& c0 = row.chips.front();
            gl.fill({c0.x - 8 * ui, c0.y, 3 * ui, c0.h}, kAccent);
        }
        for (size_t c = 0; c < row.chips.size(); c++)
            chip(gl, row.chips[c], row.choices[c], int(c) == row.chosen, row.enabled[c], text, ui);
    }
    if (category == 2 && g.help_y > 0)
        for (size_t l = 0; l < std::size(kPadHelp); l++)
            gl.text(p.x + pad, g.help_y + float(l) * 18 * ui, std::min(13 * ui, (p.w - 2 * pad) / 40.0f), kPadHelp[l],
                    kHint);
    if (category == kButtonsCategory && g.help_y > 0) {  // what each DS button is now: "A  Right / X"
        std::vector<std::string> lines;
        size_t longest = 1;
        for (int l = 0; l < kBindHelpLines; l++) {
            std::string line;
            for (int ds : {2 * l, 2 * l + 1}) {
                const int key = s.buttons.key[size_t(ds)];
                std::string item = std::string(ntr::kDsButtonNames[ds]) + "  " +
                                   ntr::pad_short(s.buttons.pad[size_t(ds)]) + " / " +
                                   (key ? SDL_GetScancodeName(SDL_Scancode(key)) : "-");
                if (ds == ntr::kDsSelect && s.buttons.select_key2)
                    item += std::string(", ") + SDL_GetScancodeName(SDL_Scancode(s.buttons.select_key2));
                item.resize(std::max<size_t>(item.size(), 21), ' ');
                line += item;
            }
            longest = std::max(longest, line.size());
            lines.push_back(line);
        }
        const float size = std::min(13 * ui, (p.w - 2 * pad) / float(longest));
        for (int l = 0; l < kBindHelpLines; l++)
            gl.text(p.x + pad, g.help_y + float(l) * 18 * ui, size, lines[size_t(l)],
                    capture == 2 * l || capture == 2 * l + 1 ? kAccent : kHint);
    }
    std::string waiting;
    if (capture >= 0)
        waiting = std::string("Press the new button or key for ") + ntr::kDsButtonNames[capture] + " (Esc: cancel)";
    const char* hint = capture >= 0 ? waiting.c_str()
                     : s.unpaced ? "Unpaced (testing only): no frame limit, no sound; gameplay bugs may happen."
                     : category == kDevCategory && s.dev ? "Testing only. F10 pause / run, F7 one frame while paused."
                     : category == kDevCategory ? "Developer options are for testing only: gameplay bugs may happen."
                     : category == kButtonsCategory && s.rom_patched ? "Your patched ROM has its own button controls."
                     : category == kButtonsCategory && s.pad_play ? "A act, B sword, Y+B spin, A+way roll, Select+D-pad menus."
                     : category == kButtonsCategory ? "A button already in use swaps places."
                     : s.gpu_failed ? "The GPU renderer could not start: software only."
                     : category == 1 && s.interp ? "3D at 60 fps (test): blends the 3D, 1 frame more lag, more work."
                                    : "Esc: close. Arrows: choose. PgUp/PgDn: category. Tab: page.";
    const float hint_size = std::min(small, (p.w - 2 * pad) / float(std::max<size_t>(std::strlen(hint), 1)));
    gl.text(p.x + pad, win_h - pad - small, hint_size, hint, capture >= 0 ? kAccent : kHint);
}

}  // namespace ntr
