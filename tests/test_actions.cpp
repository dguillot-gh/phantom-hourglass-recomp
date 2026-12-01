// Button actions (frontend/src/ph_actions.cpp): what the game itself still sees of the buttons.
#include <cstdint>
#include <cstdio>

#include "ntr/runtime.hpp"
#include "ph_actions.hpp"

static int failures = 0;
#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                   \
        }                                                                                 \
    } while (0)

using namespace ph::actions;

namespace {
struct Frame {
    uint32_t held, pressed;
};
Frame step(Layout& l, uint32_t held, uint32_t pressed) {
    l.step(held, pressed);
    return {held, pressed};
}
constexpr uint32_t kDpad = ntr::KeyUp | ntr::KeyDown | ntr::KeyLeft | ntr::KeyRight;
constexpr uint32_t kFace = ntr::KeyA | ntr::KeyB | ntr::KeyX | ntr::KeyY;
}  // namespace

// The face buttons and the D-pad never reach the game (they are Link's moves); L, R and Start do.
static void test_strip() {
    Layout l;
    Frame f = step(l, kFace | kDpad, kFace | kDpad);
    CHECK(f.held == 0 && f.pressed == 0);
    f = step(l, ntr::KeyL | ntr::KeyR | ntr::KeyStart | ntr::KeyA, ntr::KeyStart);
    CHECK(f.held == (ntr::KeyL | ntr::KeyR | ntr::KeyStart) && f.pressed == ntr::KeyStart);
}

// Select + D-pad: the D-pad's own screens (Up excepted: the Collection); Select itself is not passed on meanwhile.
static void test_select_dpad() {
    Layout l;
    Frame f = step(l, ntr::KeySelect, ntr::KeySelect);
    CHECK(f.held == 0 && f.pressed == 0);
    f = step(l, ntr::KeySelect | ntr::KeyLeft, ntr::KeyLeft);
    CHECK(f.held == ntr::KeyLeft && f.pressed == ntr::KeyLeft);
    f = step(l, ntr::KeySelect | ntr::KeyLeft | ntr::KeyA, ntr::KeyA);
    CHECK(f.held == ntr::KeyLeft && f.pressed == 0);
    // Let go after using the D-pad: no Collection.
    f = step(l, 0, 0);
    CHECK(f.held == 0 && f.pressed == 0);
    for (int i = 0; i < 6; i++) CHECK(step(l, 0, 0).held == 0);
}

// Select alone, let go: the Collection (Select tapped for the game for a few frames, pressed once).
static void test_select_tap() {
    Layout l;
    step(l, ntr::KeySelect, ntr::KeySelect);
    step(l, ntr::KeySelect, 0);
    Frame f = step(l, 0, 0);
    CHECK(f.held == ntr::KeySelect && f.pressed == ntr::KeySelect);
    int frames = 1;
    while ((f = step(l, 0, 0)).held & ntr::KeySelect) {
        CHECK(f.pressed == 0);
        frames++;
    }
    CHECK(frames >= 2 && frames <= 8);
}

// Select + Up: the Collection too, at once; Up itself does not reach the game.
static void test_select_up() {
    Layout l;
    step(l, ntr::KeySelect, ntr::KeySelect);
    Frame f = step(l, ntr::KeySelect | ntr::KeyUp, ntr::KeyUp);
    CHECK(!(f.held & ntr::KeyUp) && (f.pressed & ntr::KeySelect));
    f = step(l, ntr::KeySelect | ntr::KeyUp, 0);
    CHECK(!(f.held & ntr::KeyUp) && !(f.pressed & ntr::KeySelect));
    // Let go: no second Collection.
    for (int i = 0; i < 8; i++) step(l, 0, 0);
    f = step(l, 0, 0);
    CHECK(f.held == 0 && f.pressed == 0);
}

// A Select pressed and let go before the next frame (a quick tap on the phone's screen): a tap all the same.
static void test_select_quick_tap() {
    Layout l;
    Frame f = step(l, 0, ntr::KeySelect);
    CHECK(f.held == ntr::KeySelect && f.pressed == ntr::KeySelect);
    f = step(l, 0, 0);
    CHECK(f.held == ntr::KeySelect && f.pressed == 0);
}

// The pointer: hidden where Link moves; elsewhere the D-pad and stick move it, A touches there, B the back arrow.
static void test_pointer() {
    Pointer p;
    CHECK(!p.step(false, ntr::KeyA, ntr::KeyA, 0, 0).on && !p.shown());
    Pointer::Touch t = p.step(true, 0, 0, 0, 0);
    CHECK(p.shown() && !t.on && p.x() == 128.0f && p.y() == 96.0f);
    for (int i = 0; i < 10; i++) p.step(true, ntr::KeyRight, 0, 0, 0);
    CHECK(p.x() > 140.0f && p.y() == 96.0f);
    const float x = p.x();
    p.step(true, 0, 0, 0.0f, -1.0f);  // (the stick, pushed up all the way)
    CHECK(p.x() == x && p.y() < 92.0f);
    t = p.step(true, ntr::KeyA, ntr::KeyA, 0, 0);
    CHECK(t.on && t.x == int(p.x() + 0.5f) && t.y == int(p.y() + 0.5f));
    t = p.step(true, 0, ntr::KeyB, 0, 0);
    CHECK(t.on && t.x == Pointer::kBackX && t.y == Pointer::kBackY);
    for (int i = 0; i < 3; i++) p.step(true, 0, 0, 0, 0);
    CHECK(!p.step(true, 0, 0, 0, 0).on);
    for (int i = 0; i < 200; i++) p.step(true, ntr::KeyLeft | ntr::KeyUp, 0, 0, 0);
    CHECK(p.x() == 0.0f && p.y() == 0.0f);  // (kept on the screen)
}

// Select + Start (the program's menu): the game gets neither, and no Collection after; reset() forgets a Select.
static void test_select_start() {
    Layout l;
    step(l, ntr::KeySelect, ntr::KeySelect);
    Frame f = step(l, ntr::KeySelect | ntr::KeyStart, ntr::KeyStart);
    CHECK(f.held == 0 && f.pressed == 0);
    for (int i = 0; i < 6; i++) CHECK(step(l, 0, 0).held == 0);
    Layout m;
    step(m, ntr::KeySelect, ntr::KeySelect);
    m.reset();
    for (int i = 0; i < 6; i++) CHECK(step(m, 0, 0).held == 0);
}

// An item held: the pointer starts where it is placed (on Link) and B is not the back arrow.
static void test_pointer_item() {
    Pointer p;
    p.place(40.0f, 150.0f);
    Pointer::Touch t = p.step(true, ntr::KeyR, ntr::KeyB, 0, 0, true);
    CHECK(p.x() == 40.0f && p.y() == 150.0f && !t.on);
    t = p.step(true, ntr::KeyR | ntr::KeyA, ntr::KeyA, 0, 0, true);
    CHECK(t.on && t.x == 40 && t.y == 150);
    p.place(400.0f, -5.0f);
    CHECK(p.x() == 255.0f && p.y() == 0.0f);
}

// The pointer is drawn with a controller connected, else only once its keys are used.
static void test_pointer_visible() {
    Pointer p;
    p.step(true, 0, 0, 0, 0);
    CHECK(p.shown() && p.visible(true) && !p.visible(false));
    p.step(true, ntr::KeyRight, 0, 0, 0);
    CHECK(p.visible(false));
    p.step(false, 0, 0, 0, 0);
    p.step(true, 0, 0, 0, 0);
    CHECK(!p.visible(false));  // (a new screen: hidden again)
    p.step(true, 0, ntr::KeyB, 0, 0);
    CHECK(p.visible(false));
    p.step(false, 0, 0, 0, 0);
    p.step(true, 0, ntr::KeyLeft, 0, 0);  // (a quick tap: pressed, not held)
    CHECK(p.visible(false));
}

int main() {
    test_strip();
    test_pointer_visible();
    test_select_start();
    test_pointer_item();
    test_pointer();
    test_select_quick_tap();
    test_select_dpad();
    test_select_tap();
    test_select_up();
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("actions: ok\n");
    return 0;
}
