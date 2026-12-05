// The PC's side menu (F1 or Esc): a panel over the right part of the window, the game still running beside it
// (laid out like the Android app's menu). Three pages: Settings (screen, renderer and resolution (1x-8x with the GPU
// renderer), picture, FPS counter, fullscreen, continue from where you quit, report a bug, quit), Save states (12 slots
// with a picture of each, save and load) and Trophies (the game's achievements; "Coming soon" in a game without them).
// The main thread handles its input; the game thread draws it (both from the same geometry).
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <string>
#include <vector>

#include "achievement_view.hpp"
#include "button_map.hpp"
#include "layout.hpp"

namespace ntr {

class GlPresenter;

constexpr int kStateSlots = 12;

// What the menu shows and changes.
struct MenuState {
    ntr::Layout layout = ntr::Layout::Bottom;
    bool gpu = false;          // the GPU (OpenGL) renderer, else the software one
    int scale = 4;             // the GPU renderer's internal resolution: 2, 4, 6 or 8
    bool smooth = false;       // smooth instead of sharp pixels
    bool fps = false;          // FPS counter
    bool fullscreen = false;
    bool gpu_failed = false;   // the GPU renderer could not start (the game is on the software one)
    int slot = 1;              // the save state slot chosen (1-12)
    std::array<std::string, kStateSlots> slot_time{};  // when each slot was saved ("" = empty)
    int fps_corner = 1;        // the FPS counter's corner of the picture (0 top left .. 3 bottom right)
    bool stretch = false;      // the picture stretched over the window
    std::string resume_time;   // when the resume state (Continue) was written ("" = none)
    bool stick = false;        // a gamepad's left stick moves Link as an analog stick (else it is the D-pad)
    bool wide = false;         // widescreen (GPU and Compute renderers)
    int wide_mode = 1;         // with wide: 1 16:9, 2 21:9, 3 16:10
    int textures = 0;          // the 3D's textures (GPU renderer): 0 the DS's pixels, 1 smooth, 2 sharp, 3 xBR
    int fixes = 0;             // 3D fixes, bits: 1 fewer seams (GPU renderer), 2 stable textures
    bool interp = false;       // 3D at 60 fps by blending the game's 30 fps 3D (a test)
    bool compute = false;      // with gpu: the compute-shader renderer (texture filtering is unavailable)
    int language = -1;         // DS firmware language: -1 auto (system locale), 1 EN, 2 FR, 3 DE, 4 IT, 5 ES
    bool europe = false;       // a Europe ROM (AZEP, BKIP): also carries German and Italian
    bool hd_text = false;      // HD vector dialogue text (Inter Bold TrueType font)
    bool unpaced = false;      // developer option (testing only): no frame limit; not saved
    bool subtitles = false;    // Top screen dialogue replicated as subtitles on touch screen
    ntr::ButtonMap buttons = ntr::default_button_map();  // the pad editor's map (Buttons category)
    int pad_mode = 0;          // the controls: 0 Auto (a controller in use: the pointer, no on-screen buttons), 1 Controller, 2 Touch
    bool pad_play = true;      // Button actions: the game's actions on the buttons (<game>_actions.hpp)
    bool rom_patched = false;  // a game built from a D-pad patched ROM: its own code does that (Button actions off)
    AchievementsSnapshot achievements{};  // the Trophies page (empty: the game has none yet, "Coming soon")
    // Developer only (--dev or dev=1 in settings.ini; never shown to players): the test state library, the states in
    // the data folder's teststates/ (labels), and the one chosen; "Jump to" loads it (MenuResult::LoadTestState).
    bool dev = false;
    std::vector<std::string> test_states;
    int test_state = 0;
    // Developer only (same flag): the debug rows. The overlay (live info: renderer, FPS, frame times, ROM, build, and
    // an outline on the wide screen), the game's speed (0 1x, 1 2x, 2 4x, 3 unlimited) and a pause for frame advance.
    bool debug_overlay = false;
    int debug_speed = 0;
    bool debug_hold = false;
    // Developer only (same flag; PH): the warp. The course list (labels, by course id), the destination chosen (course,
    // map, entrance) and whether it is armed (the next exit Link takes leads there: MenuResult::WarpArm / WarpCancel).
    std::vector<std::string> warp_courses;
    int warp_course = 0, warp_map = 0, warp_entrance = 0;
    bool warp_armed = false;
};

enum class MenuResult { None, Changed, Quit, SaveState, LoadState, Continue, ResetAchievements, ReportBug, LoadTestState, DebugSave, DebugLoad, OpenLog, WarpArm, WarpCancel };

class Menu {
public:
    bool open = false;
    int page = 0;  // 0 Settings, 1 Save states, 2 Trophies (achievements)
    int selected = 0;
    int category = 0;    // Settings: 0 Display, 1 Graphics, 2 Game, 3 Buttons, 4 Dev (only that category's rows are shown)
    int capture = -1;    // Buttons: the DS button waiting for its new gamepad button or key (-1: none)
    int bind_focus = 0;  // Buttons: the DS button the keyboard / gamepad has chosen (0-11)
    int ach_filter = 0;  // 0 All, 1 Unlocked, 2 Locked
    int ach_scroll = 0;
    bool ach_reset_confirm = false;

    MenuResult key(SDL_Scancode key, MenuState& s);
    // While `capture` waits: the gamepad button (or -1) or key (or 0) pressed. Esc cancels; a reserved pad button
    // (L3, R3, Guide) is ignored, so the editor keeps waiting.
    MenuResult bind_input(int pad, int scancode, MenuState& s);
    // A click at window pixel (x, y); a click beside the panel closes it.
    MenuResult click(float x, float y, float win_w, float win_h, float ui, MenuState& s);
    // Mouse wheel scroll (positive y = scroll up).
    void wheel(float delta_y, const MenuState& s);
    // `thumbnail(slot, where)` draws a slot's picture (slot 0-11).
    template <class Thumb>
    void draw(GlPresenter& gl, const MenuState& s, float win_w, float win_h, float ui, float fps, Thumb thumbnail) const {
        draw_panel(gl, s, win_w, win_h, ui, fps);
        if (page == 1) {
            const Geometry g = geometry(s, win_w, win_h, ui, category);
            for (int i = 0; i < kStateSlots; i++)
                if (!s.slot_time[size_t(i)].empty()) thumbnail(i, g.thumbs[size_t(i)]);
        }
    }

private:
    struct Row {
        std::string label;
        std::vector<std::string> choices;  // one choice: a button
        int chosen = 0;
        std::vector<bool> enabled;
        ntr::Rect label_at;
        std::vector<ntr::Rect> chips;
    };
    struct Geometry {
        ntr::Rect panel;
        std::array<ntr::Rect, 3> tabs;
        std::vector<Row> rows;                  // Settings (only the chosen category's rows have chips)
        float help_y = 0;                       // Settings, Game category: where the gamepad's buttons are listed
        std::array<ntr::Rect, kStateSlots> cards{};  // Save states: each slot's card, its picture, the save/load buttons
        std::array<ntr::Rect, kStateSlots> thumbs{};
        std::array<ntr::Rect, 2> buttons{};
        // Achievements page: filter chips (All/Unlocked/Locked), scroll buttons (Prev/Next), Reset button
        std::array<ntr::Rect, 3> ach_filters{};
        std::array<ntr::Rect, 3> ach_buttons{};      // 0 Prev, 1 Next, 2 Reset
        ntr::Rect ach_list{};
    };
    static Geometry geometry(const MenuState& s, float win_w, float win_h, float ui, int category, int capture = -1,
                             int focus = -1);
    static ntr::Rect panel(float win_w, float win_h, float ui);
    static MenuResult choose(int row, int choice, MenuState& s);
    void draw_panel(GlPresenter& gl, const MenuState& s, float win_w, float win_h, float ui, float fps) const;
};

}  // namespace ntr
