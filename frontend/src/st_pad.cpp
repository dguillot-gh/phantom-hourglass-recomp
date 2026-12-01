// The D-pad controls, native: what d0k3's D-pad patch (v0.9c, ST-PORT.md) changes in the game's code, done by hooks
// (hooks.txt), so a game built from any release's clean ROM has them, the US one and both European ones.
//
// The patch branches from 10 places in the game's code into 12 routines of its own (0x02044B00..0x02044D78 of its
// ARM9). Each hook below is one of those places and does what the patch's routine does there:
//
//   - the D-pad (or the analog stick) walks and runs Link (Y held: walk) where the game stops him for want of a stylus;
//   - A taps the ground just in front of Link (talk, pick up, attack) when no direction is held, and A with a direction
//     rolls; B swings the sword (with a direction: the other swing); B + Y (or X) spins (the patch's 0x02044CE0);
//   - holding A counts as the stylus held for the function at 0x02070128 (the patch's 0x02044D44);
//   - (the patch's other 4 places move the game's own uses of Right, Down and Select on the field to Select + Right,
//     Select + Down and Select + Up, and one of A / Left (overlay 93) to Select + Left. That is the frontend's now, as
//     in Phantom Hourglass: the game sees the D-pad only with Select held, Select + Up as Select - st_actions.hpp,
//     Layout - so there are no hooks there.)
//
// A build made from the patched ROM has the patch's code at these places, so its hooks.txt lines are left out there
// (each names the clean instruction it expects), and the call-site hooks act only on the clean ROM's return address.
//
// The "Button actions" setting (st_actions.hpp) turns them on (the default) or off: off, each hook lets the game's
// own code run (the analog stick still moves Link). They are off too while the pointer is on the touch screen.
// They read the player's buttons (st::set_buttons), not the game's: it no longer sees the face buttons or the D-pad.
// st_pad_field tells the frontend whether Link can move (else the pointer shows).
// The `at` hooks return 0: the instruction there still runs after them (nonzero would skip it).
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ntr/runtime.hpp"
#include "st_hooks.hpp"
#include "st_stick.hpp"

namespace {

// The player's buttons (DS bits), from the frontend each frame (st::set_buttons): the game itself no longer sees the
// face buttons or the D-pad (st_actions.hpp, Layout), so the hooks read them here, as in Phantom Hourglass.
constexpr uint32_t kX = 0x400;  // (DS bit 10)
constexpr uint32_t kA = 0x001, kB = 0x002, kSelect = 0x004, kRight = 0x010, kLeft = 0x020, kUp = 0x040, kDown = 0x080,
                   kY = 0x800, kDirs = 0x0F0;

uint32_t g_held = 0;     // held this frame (the stick's direction in it)
uint64_t g_frame = 0;
uint64_t g_pressed_at[16] = {};  // frame each button was last pressed

// Each hook takes a press once (a press may land on a frame the game does not look): pressed in the last few frames
// and not taken by this hook yet. (Phantom Hourglass's ph_pad_hooks.cpp)
enum Site { kSlash, kTap, kSites };
uint64_t g_taken[kSites][16] = {};
bool take(Site site, uint32_t buttons) {
    for (int b = 0; b < 16; b++) {
        if (!(buttons & (1u << b)) || !g_pressed_at[b] || g_frame - g_pressed_at[b] > 3) continue;
        if (g_taken[site][b] == g_pressed_at[b]) continue;
        g_taken[site][b] = g_pressed_at[b];
        return true;
    }
    return false;
}

// The camera's yaw (r0 = the camera); every register is put back after the call.
uint32_t camera_yaw(NtrCpu* c, uint32_t camera) {
    uint32_t saved[16];
    std::memcpy(saved, c->r, sizeof saved);
    c->r[0] = camera;
    ntr_call(c, st::addresses().camera_yaw);
    const uint32_t yaw = c->r[0];
    std::memcpy(c->r, saved, sizeof saved);
    return yaw;
}

// Calls a hooked function's own body from its `instead` hook (the hook sees `inside` set and lets it run).
thread_local bool inside = false;

std::atomic<bool> g_active{true};  // Button actions on (st::set_pad_active)
std::atomic<bool> g_play{true};    // the Button actions setting itself (st::set_pad_play; the pointer aside)
std::atomic<int> g_free{0};        // field updates left that count as "Link can move" (st_pad_field)
bool g_debug = std::getenv("ST_PAD_DEBUG") != nullptr;  // (the pad's debug log)

}  // namespace

namespace st {
void set_pad_active(bool on) { g_active = on; }
void set_pad_play(bool on) { g_play = on; }
void set_buttons(uint32_t held, uint32_t pressed) {
    g_frame++;
    g_held = held | stick_held();  // (the stick pushed is a direction held, as the D-pad's nearest of eight ways)
    for (int b = 0; b < 16; b++)
        if (pressed & (1u << b)) g_pressed_at[b] = g_frame;
}
uint32_t pad_held() { return g_held; }
void set_pad_debug(bool on) { g_debug = on; }
bool pad_debug() { return g_debug; }
bool link_free_frame() {
    const int v = g_free.load();
    if (v > 0) g_free = v - 1;
    return v > 0;
}
}  // namespace st

// Overlay 17 func_ov017_020be44c (UnkStruct_027e0ce0_40_Base_14: the touch movement; r2 = whether the player controls
// Link now), `before`. func_ov017_020bcde8 calls it every field update, with false while a conversation, an event or a
// pause holds Link; it is not called at all on the game's other screens. A few frames' grace: the field may update
// every second frame.
extern "C" void st_pad_field(NtrCpu* c) { g_free = (c->r[2] & 0xFF) != 0 ? 3 : 0; }

// Overlay 0 0x02096AD4 (UnkStruct_027e0ce0_40_Base_14::func_ov000_02096af4: Link stops), `instead`. Called by the
// touch movement (func_ov017_020be44c) when no stylus is down, where the patch calls its 0x02044B28 instead: the stick
// (st_stick_move) or the D-pad moves Link and he does not stop.
extern "C" int st_pad_move(NtrCpu* c) {
    if (c->r[14] != st::addresses().pad_move_ret) return 0;
    if (st_stick_move(c)) return 1;
    if (!g_active) return 0;
    const uint32_t h = g_held;
    if (h & kSelect) return 0;
    // The patch's table (0x02044BA4): a direction, and its angle from the camera's (0 is towards it, down the screen).
    static const struct {
        uint32_t keys, angle;
    } kDir[] = {{kUp, 0x8000}, {kDown, 0x0000}, {kLeft, 0xC000}, {kRight, 0x4000},
                {kUp | kRight, 0x6000}, {kDown | kRight, 0x2000}, {kUp | kLeft, 0xA000}, {kDown | kLeft, 0xE000}};
    uint32_t angle = 0x10000;
    for (const auto& d : kDir)
        if ((h & kDirs) == d.keys) angle = d.angle;
    if (angle > 0xFFFF) return 0;
    const uint32_t obj = c->r[4];  // (= r0)
    ntr_wr32(c, obj + 0x3C, (h & kY) ? 0x60000u : 0x5F0000u);  // the stylus's distance: 96 (walk) or 1520 pixels
    const uint32_t a = (camera_yaw(c, c->r[8]) + angle) & 0xFFFFu;
    ntr_wr16(c, obj + 0x44, a);
    ntr_wr16(c, obj + 0x40, 0);
    ntr_wr16(c, obj + 0x5C, 0);
    ntr_wr16(c, obj + 0x46, a);
    return 1;
}

// Overlay 0 0x02088834 (r0 = Link's sword state; 1 when a stylus slash is under way), `instead`. From 0x020888F0
// (which slash: its r4, -1 for none) the patch's 0x02044CB8 also makes B a slash (2) and B with a direction another (3).
extern "C" int st_pad_action(NtrCpu* c) {
    if (c->r[14] != st::addresses().pad_action_ret || !g_active) return 0;
    const uint32_t s = c->r[0];
    uint32_t r = 0;  // (the function's own test, a leaf: it is done here)
    if (int32_t(ntr_rd32(c, s + 0x6C)) > 2048) {
        const int32_t t = int16_t(ntr_rd16(c, s + 0x70)), u = int16_t(ntr_rd16(c, s + 0x54));
        if (t > 0 && t <= u && u < t + 15) r = 1;
    }
    if (take(kSlash, kB)) c->r[4] = (g_held & kDirs) ? 3 : 2;
    c->r[0] = r;
    return 1;
}

// Overlay 0 0x02070128 (r0 = an object; whether the stylus is held, for it), `instead`: 0 becomes 95 while A is held
// (the patch's 0x02044D44).
extern "C" int st_pad_a_hold(NtrCpu* c) {
    if (!g_active) return 0;
    const uint32_t obj = c->r[0];
    uint32_t r = 0;  // (the function's own: its literal at + 0x18 is the address of a byte flag 0x28 on)
    if (ntr_rd8(c, obj + 5) != 0) r = ntr_rd8(c, ntr_rd32(c, st::addresses().pad_a_hold_fn + 0x18) + 0x28);
    if (r == 0 && (g_held & kA)) r = 95;
    c->r[0] = r;
    return 1;
}

// (Link's place on the touch screen, kept by st_pad_a_tap below: -1 until known)
namespace {
int g_link_x = -1, g_link_y = -1;

// A: whom it is for - the nearest actor whose edge is this close to Link, this near the way he faces (as Phantom
// Hourglass: 5 units, Link walks over to them as after a stylus tap, and within 60 degrees of his facing).
// gpActorManager (DTCM 0x027E0CE4 in every release): ActorManager, Actor** mActorTable +0, mActorTableEnd +4. Actor
// (include/Actor/Actor.hpp): VecFx32 mPos +4, Sphere* mUnk_30 +0x30 (its hit sphere: center offset +0, radius +0xC;
// <= 0: none), mFlags +0x58 (Alive 1, Visible 2). Link and Phantom Zelda are players (PlayerActorBase, not an Actor:
// include/Player), never in this table, so A is never for her.
constexpr uint32_t kActorManager = 0x027E0CE4;
constexpr uint32_t kActorPos = 0x04, kActorSphere = 0x30, kActorFlags = 0x58;
constexpr double kReach = 5.0 * 4096, kReachCos = 0.5;

bool guest(uint32_t a) { return a - 0x02000000u < 0x400000u; }

// The actor A is for (its address), or 0. `link`: Link's VecFx32; `facing`: his world angle (0 towards +z, 0x4000 +x).
uint32_t aim_actor(NtrCpu* c, uint32_t link, uint32_t facing) {
    const uint32_t mgr = ntr_rd32(c, kActorManager);
    if (!guest(mgr)) return 0;
    const uint32_t table = ntr_rd32(c, mgr), end = ntr_rd32(c, mgr + 4);
    if (!guest(table) || end < table) return 0;
    const uint32_t count = std::min<uint32_t>((end - table) / 4, 1024);
    const double lx = double(int32_t(ntr_rd32(c, link))), lz = double(int32_t(ntr_rd32(c, link + 8)));
    const double r = double(facing & 0xFFFF) * (6.283185307179586 / 65536.0), fx = std::sin(r), fz = std::cos(r);
    uint32_t best = 0;
    double best_score = 1e30;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t a = ntr_rd32(c, table + 4 * i);
        if (!guest(a) || (ntr_rd32(c, a + kActorFlags) & 3) != 3) continue;  // (alive and shown)
        const uint32_t sphere = ntr_rd32(c, a + kActorSphere);
        if (!guest(sphere)) continue;
        const double dx = double(int32_t(ntr_rd32(c, a + kActorPos))) - lx;
        const double dz = double(int32_t(ntr_rd32(c, a + kActorPos + 8))) - lz;
        const double d = std::hypot(dx, dz);
        const double size = double(int32_t(ntr_rd32(c, sphere + 0xC)));
        if (d < 1.0 || d > 7.0 * 4096) continue;
        const double cosine = (dx * fx + dz * fz) / d, edge = d - std::max(0.0, size);
        if (g_debug)
            std::fprintf(stderr, "pad: A sees an actor (vtable %08x) at %.2f units (sphere %.2f), %.0f degrees off\n",
                         unsigned(ntr_rd32(c, a)), d / 4096.0, size / 4096.0,
                         std::acos(std::clamp(cosine, -1.0, 1.0)) * 57.29577951308232);
        if (size <= 0 || edge > kReach || cosine < kReachCos) continue;
        const double score = edge * (2.0 - cosine);  // (near, and straight ahead, first)
        if (score < best_score) best_score = score, best = a;
    }
    return best;
}
}  // namespace
namespace st {
bool link_on_screen(int& x, int& y) {
    if (g_link_x < 0) return false;
    x = g_link_x, y = g_link_y;
    return true;
}
}  // namespace st

// Overlay 17 0x020BE4E4 in func_ov017_020be44c (the touch movement; r0 = r8 = the camera, r4 = Link's touch control,
// r5 = Link's position), `at`: A pressed, with no direction held, touches the screen 30 pixels in front of Link, as
// the patch's 0x02044BFC does. The function then goes on as for a stylus.
extern "C" int st_pad_a_tap(NtrCpu* c) {
    if (!g_play) return 0;
    const uint32_t p = kA;  // (the pressed buttons, as the patch passes them on)
    const uint32_t camera = c->r[0], touch = c->r[4];
    uint32_t saved[16];
    std::memcpy(saved, c->r, sizeof saved);
    // Link on the touch screen, every field update (where an item's pointer starts, st::link_on_screen): the game's
    // own world-to-screen.
    c->r[13] -= 16;  // (a Vec2s on the stack: Link's place on the screen)
    const uint32_t out = c->r[13];
    c->r[0] = camera, c->r[1] = out, c->r[2] = saved[5], c->r[3] = p;
    ntr_call(c, st::addresses().pad_world_to_screen);
    int32_t x = int16_t(ntr_rd16(c, out)), y = int16_t(ntr_rd16(c, out + 2));
    std::memcpy(c->r, saved, sizeof saved);
    if (x >= 0 && x < 256 && y >= 0 && y < 192) g_link_x = x, g_link_y = y;
    if (!g_active || (g_held & kDirs) || !take(kTap, kA)) return 0;
    // Someone or something in reach the way he faces (his heading: + 0x44, world): a tap on its middle (its hit
    // sphere's height above it, 0.25 to 2 units), as in Phantom Hourglass.
    bool aimed = false;
    if (const uint32_t actor = aim_actor(c, saved[5], ntr_rd16(c, touch + 0x44))) {
        const uint32_t pos = actor + kActorPos, sphere = ntr_rd32(c, actor + kActorSphere);
        const int32_t up = std::clamp(int32_t(ntr_rd32(c, sphere + 4)), 1024, 8192);
        c->r[13] = saved[13] - 32;  // (out: a Vec2s at sp, the point: a VecFx32 at sp + 16)
        const uint32_t point = c->r[13] + 16;
        ntr_wr32(c, point, ntr_rd32(c, pos));
        ntr_wr32(c, point + 4, ntr_rd32(c, pos + 4) + uint32_t(up));
        ntr_wr32(c, point + 8, ntr_rd32(c, pos + 8));
        c->r[0] = camera, c->r[1] = c->r[13], c->r[2] = point, c->r[3] = 0;  // (as the function's own call)
        ntr_call(c, st::addresses().pad_world_to_screen);
        const int32_t tx = int16_t(ntr_rd16(c, saved[13] - 32)), ty = int16_t(ntr_rd16(c, saved[13] - 30));
        std::memcpy(c->r, saved, sizeof saved);
        if (tx >= 0 && tx < 256 && ty >= 0 && ty < 192) {
            if (g_debug) std::fprintf(stderr, "pad: A aims at an actor: link %d,%d -> touch %d,%d\n", x, y, tx, ty);
            x = tx, y = ty, aimed = true;
        }
    }
    // Else Link's facing from the camera (not wrapped, as the patch compares it), and the patch's 30-pixel offsets.
    if (!aimed) {
        const int32_t a = int32_t(camera_yaw(c, camera) + ntr_rd16(c, touch + 0x44));
        x += a == 0 ? 0 : a < 0x8000 ? 30 : a > 0x8000 ? -30 : 0;
        y += a <= 0x4000 ? (a < 0x4000 ? 30 : 0) : a > 0xC000 ? 30 : a < 0xC000 ? -30 : 0;
    }
    ntr_wr8(c, touch + 0x0C, 1);
    ntr_wr16(c, touch + 0x0E, uint32_t(x) & 0xFFFFu);
    ntr_wr16(c, touch + 0x10, uint32_t(y) & 0xFFFFu);
    c->r[0] = touch, c->r[1] = 2;
    ntr_call(c, st::addresses().pad_touch_update);  // TouchControl::UpdateFlags(2)
    std::memcpy(c->r, saved, sizeof saved);
    c->r[1] = ntr_rd8(c, touch + 0x0C);  // (the function read it just before: now touched)
    return 0;
}

// Overlay 17 0x020BD324 in func_ov017_020bd300 (r7 = Link's action state, r12 its new flags), `at`: A held with a
// direction adds flag 2 (a roll) and clears + 0x1C, as the patch's 0x02044D10.
extern "C" int st_pad_roll(NtrCpu* c) {
    const uint32_t h = g_held;
    if (!g_active || !(h & kA) || !(h & kDirs)) return 0;
    c->r[12] |= 2;
    ntr_wr32(c, c->r[7] + 0x1C, 0);
    return 0;
}

// Overlay 102 0x0218321C (UnkStruct_027e0ce0_40_Base_74::func_ov102_0218323c), `instead`: called from
// func_ov017_020bcde8, after which B + Y held sets its object's + 0x58 to 5 (the patch's 0x02044CE0): the spin attack.
// X held does it too, as in Phantom Hourglass.
extern "C" int st_pad_by(NtrCpu* c) {
    if (inside || c->r[14] != st::addresses().pad_by_ret || !g_active) return 0;
    const uint32_t obj = c->r[0];
    inside = true;
    ntr_call(c, st::addresses().pad_by_fn);
    inside = false;
    if ((g_held & (kB | kY)) == (kB | kY) || (g_held & kX)) ntr_wr32(c, obj + 0x58, 5);
    return 1;
}

// Overlay 26 func_ov026_02102924 (r0 = a TrainSpeedPreset index; returns the preset: zeldaret/st
// src/026_Train/code_02102924.cpp), `instead`. d0k3's QoL patch's train overdrive, done here: the Default preset's
// speeds (each a target speed and its acceleration) as the buttons have them when the game asks for it - 2nd gear and
// reverse 1.5 times the game's, L or R held a boost (1st and 2nd gear 4 times the game's 2nd, reverse 4 times its
// reverse), and L + R together while boosting 8 times, until both are let go. After a boost the train coasts back
// to its speed (the patch brakes it hard). With Button actions off the game's own values are put back.
namespace {
constexpr uint32_t kL = 0x200, kR = 0x100;
struct TrainSpeeds {
    int32_t reverse, reverse_acc, slow, slow_acc, fast, fast_acc, decel;  // (+0x00 +0x04 +0x10 +0x14 +0x18 +0x1C +0x24)
};
constexpr TrainSpeeds kGame = {-143, 50, 115, 50, 193, 20, 12};     // the game's Default preset
constexpr TrainSpeeds kTuned = {-215, 72, 115, 50, 289, 30, 18};    // without a boost
constexpr TrainSpeeds kBoost = {-572, 100, 772, 80, 772, 80, 18};   // L or R held
constexpr TrainSpeeds kBoost8 = {-572, 100, 772, 80, 1544, 160, 18};  // L + R, then either held
bool g_train_set = false;   // the preset holds our values
bool g_train_8 = false;     // the 8x boost is on
}  // namespace

extern "C" int st_train_speed(NtrCpu* c) {
    if (inside) return 0;
    const uint32_t index = c->r[0];
    inside = true;
    ntr_call(c, st::addresses().train_speed_preset);  // (the game's own: r0 = the preset)
    inside = false;
    const uint32_t p = c->r[0];
    if (index != 0 || p - 0x02000000u >= 0x400000u) return 1;  // (the Default preset only, as the patch)
    if (!g_play) {
        if (!g_train_set) return 1;
        g_train_set = false, g_train_8 = false;
    }
    const uint32_t h = g_play ? g_held : 0;
    const bool boost = (h & (kL | kR)) != 0;
    if ((h & (kL | kR)) == (kL | kR)) g_train_8 = true;
    if (!boost) g_train_8 = false;
    const TrainSpeeds& v = !g_play ? kGame : !boost ? kTuned : g_train_8 ? kBoost8 : kBoost;
    ntr_wr32(c, p + 0x00, uint32_t(v.reverse));
    ntr_wr32(c, p + 0x04, uint32_t(v.reverse_acc));
    ntr_wr32(c, p + 0x10, uint32_t(v.slow));
    ntr_wr32(c, p + 0x14, uint32_t(v.slow_acc));
    ntr_wr32(c, p + 0x18, uint32_t(v.fast));
    ntr_wr32(c, p + 0x1C, uint32_t(v.fast_acc));
    ntr_wr32(c, p + 0x24, uint32_t(v.decel));
    if (g_play) g_train_set = true;
    return 1;
}
