// Button actions (frontend/src/ph_actions.cpp): the layout (buttons -> moves and actions) and the strokes drawn.
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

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

static void test_layout() {
    Layout l;
    // The D-pad runs; Y + D-pad walks; nothing of it reaches the DS.
    Play p = l.step(ntr::KeyRight, ntr::KeyRight, 0, 0, true, false);
    CHECK(p.move_x == 1.0f && p.move_y == 0.0f && !(p.held & ntr::KeyRight));
    p = l.step(ntr::KeyUp | ntr::KeyY, 0, 0, 0, true, false);
    CHECK(p.move_y < 0 && p.move_y > -0.5f && !(p.held & ntr::KeyY));
    // A: act; A + direction: roll that way.
    p = l.step(ntr::KeyA, ntr::KeyA, 0, 0, true, false);
    CHECK(p.act == Act::Action && !(p.held & ntr::KeyA) && !(p.pressed & ntr::KeyA));
    p = l.step(ntr::KeyA | ntr::KeyLeft, ntr::KeyA, 0, 0, true, false);
    CHECK(p.act == Act::Roll && p.dir_x == -1.0f);
    p = l.step(ntr::KeyA, ntr::KeyA, 0.0f, 0.9f, true, false);  // (the analog stick's way)
    CHECK(p.act == Act::Roll && p.dir_y > 0.99f);
    // B: slash; B + direction: thrust; Y + B and X: spin.
    CHECK(l.step(ntr::KeyB, ntr::KeyB, 0, 0, true, false).act == Act::Slash);
    CHECK(l.step(ntr::KeyB | ntr::KeyDown, ntr::KeyB, 0, 0, true, false).act == Act::Thrust);
    CHECK(l.step(ntr::KeyB | ntr::KeyY, ntr::KeyB, 0, 0, true, false).act == Act::Spin);
    CHECK(l.step(ntr::KeyX, ntr::KeyX, 0, 0, true, false).act == Act::Spin);
    // L, R and Start go to the DS.
    p = l.step(ntr::KeyL | ntr::KeyStart, ntr::KeyStart, 0, 0, true, false);
    CHECK((p.held & ntr::KeyL) && (p.pressed & ntr::KeyStart) && p.act == Act::None);
}

static void test_select() {
    Layout l;
    // Select + Left: the D-pad's own Left (the menu); no Collection when Select is let go.
    Play p = l.step(ntr::KeySelect, ntr::KeySelect, 0, 0, true, false);
    CHECK(!(p.held & ntr::KeySelect));
    p = l.step(ntr::KeySelect | ntr::KeyLeft, ntr::KeyLeft, 0, 0, true, false);
    CHECK((p.held & ntr::KeyLeft) && (p.pressed & ntr::KeyLeft) && p.move_x == 0 && !(p.held & ntr::KeySelect));
    p = l.step(0, 0, 0, 0, true, false);
    CHECK(!(p.held & ntr::KeySelect) && !(p.pressed & ntr::KeySelect));
    // Select alone: let go, it is pressed for a moment (the Collection).
    l.step(ntr::KeySelect, ntr::KeySelect, 0, 0, true, false);
    p = l.step(0, 0, 0, 0, true, false);
    CHECK((p.held & ntr::KeySelect) && (p.pressed & ntr::KeySelect));
    p = l.step(0, 0, 0, 0, true, false);
    CHECK((p.held & ntr::KeySelect) && !(p.pressed & ntr::KeySelect));
}

static void test_not_free() {
    Layout l;
    // Menus, cutscenes: the buttons as the DS's.
    Play p = l.step(ntr::KeyB | ntr::KeyLeft, ntr::KeyB, 0, 0, false, false);
    CHECK(p.held == (ntr::KeyB | ntr::KeyLeft) && p.act == Act::None && p.move_x == 0);
    // A message: A turns its page.
    p = l.step(ntr::KeyA, ntr::KeyA, 0, 0, false, true);
    CHECK(p.act == Act::Advance && !(p.held & ntr::KeyA));
}

// A fake game: PlayerControl at 0x02100000 reporting a touch's distance and angle from Link at (100, 80), Link
// facing right, the stylus free.
struct Game {
    std::map<uint32_t, uint32_t> mem;
    float link_x = 100, link_y = 80;
    Game() {
        mem[0x027E0FB8] = 0x02100000;
        mem[0x02100000 + 0x7C] = 1;
        mem[0x027E0FAC] = 0x4000;  // facing right
        mem[0x027E0F94] = 0, mem[0x027E0F9C] = 0;
    }
    void touched(int x, int y) {  // the game's numbers for this touch
        const float dx = float(x) - link_x, dy = float(y) - link_y, d = std::hypot(dx, dy);
        mem[0x02100000 + 0x10] = uint32_t(x), mem[0x02100000 + 0x14] = uint32_t(y);
        mem[0x02100000 + 0x58] = uint32_t(int32_t(d * 4096));
        const int16_t a = int16_t(std::lround(std::atan2(dx, dy) / 6.2831853 * 65536.0));
        mem[0x02100000 + 0x68] = uint32_t(uint16_t(a)) << 16;
    }
    ph::actions::Peek peek() {
        return [this](uint32_t a) { auto it = mem.find(a); return it == mem.end() ? 0u : it->second; };
    }
};

static void test_strokes() {
    Game g;
    Strokes s;
    // Link not measured yet: a probe touch, then the action from where he really is.
    s.start(Act::Action, 0, 0);
    bool touched = false;
    int tx = 0, ty = 0, lx = 0, ly = 0, first_x = -1;
    std::vector<std::pair<int, int>> drawn;
    for (int f = 0; f < 20; f++) {
        if (touched) g.touched(lx, ly);
        touched = s.frame(g.peek(), touched, lx, ly, tx, ty);
        if (touched) {
            if (first_x < 0) first_x = tx;
            drawn.push_back({tx, ty});
            lx = tx, ly = ty;
        }
    }
    CHECK(!s.busy());
    CHECK(std::fabs(s.link_x() - 100) < 1.5f && std::fabs(s.link_y() - 80) < 1.5f);
    // The last touches are the action's: just right of Link (he faces right).
    CHECK(!drawn.empty() && std::abs(drawn.back().first - 118) <= 1 && std::abs(drawn.back().second - 80) <= 1);

    // Measured now and Link has not moved: no probe, the slash crosses him at once.
    s.start(Act::Slash, 0, 0);
    drawn.clear();
    touched = false;
    for (int f = 0; f < 12; f++) {
        touched = s.frame(g.peek(), touched, lx, ly, tx, ty);
        if (touched) drawn.push_back({tx, ty}), lx = tx, ly = ty;
    }
    CHECK(drawn.size() == 5);
    CHECK(std::abs(drawn.front().first - 112) <= 1 && std::abs(drawn.back().first - 112) <= 1);  // in front of him
    CHECK(std::abs(drawn.front().second - drawn.back().second) >= 60);                           // across him

    // Link moved without a touch: measured again first.
    g.mem[0x027E0F94] = 0x2000;
    s.start(Act::Spin, 0, 0);
    int probes = 0;
    touched = false;
    for (int f = 0; f < 30; f++) {
        touched = s.frame(g.peek(), touched, lx, ly, tx, ty);
        if (touched && probes == 0 && std::abs(tx - 100) <= 1 && std::abs(ty - 80) <= 1) probes++;
        if (touched) lx = tx, ly = ty;
    }
    CHECK(probes == 1 && !s.busy());
}

int main() {
    test_layout();
    test_select();
    test_not_free();
    test_strokes();
    if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
    else std::printf("actions: all checks passed\n");
    return failures ? 1 : 0;
}
