#include "ph_pad_hooks.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "ntr/runtime.hpp"

namespace ph::padhooks {
namespace {

// The two releases (zeldaret/ph config/{usa,eur}): code that moves between them; the data below is the same in both.
struct Addresses {
    uint32_t move_site, init_touch_movement;  // PlayerControl::func_020b7924's call of InitTouchMovement
    uint32_t roll_site, roll_check;           // LinkStateRoll::vfunc_20's call of PlayerControl::func_020b12d0
    uint32_t camera_get;                      // UnkStruct_027e0f64::func_0208b180 (the map's camera)
};
constexpr Addresses kUsa = {0x020B79B0, 0x020B7888, 0x020AEC04, 0x020B1270, 0x0208B120};
constexpr Addresses kEur = {0x020B7A10, 0x020B78E8, 0x020AEC64, 0x020B12D0, 0x0208B180};
const Addresses* A = &kUsa;

constexpr uint32_t kCameraHolder = 0x027E0F64;  // UnkStruct_027e0f64* (DTCM)
constexpr uint32_t kPlayerAngle = 0x027E0FAC;   // gPlayerAngle (DTCM): the way Link faces, in the world
constexpr uint32_t kPlayerPos = 0x027E0F94;     // gPlayerPos (DTCM): Link's Vec3p (x, y, z; 4096 = 1)
constexpr uint32_t kActorManager = 0x027E0FE4;  // gActorManager (DTCM): ActorManager*
// ActorManager: u16 mMaxActors +0, mMaxActorIndex +4, Actor** mActorTable +0x10. Actor: ActorTypeId mType +4,
// Vec3p mPos +0x48 (include/Actor/ActorManager.hpp, Actor.hpp).
constexpr uint32_t kActorTable = 0x10, kActorMaxIndex = 0x04, kActorMax = 0x00, kActorType = 0x04, kActorPos = 0x48;
// Actor: Cylinder mHitbox +0x7C: Vec3p pos (above the actor's), q20 size +0xC (its radius; <= 0: none - a marker, not
// something there to touch).
constexpr uint32_t kActorHitbox = 0x7C, kActorHitboxSize = 0x88;
// A: whom it is for - the nearest actor whose edge is this close to Link, this near the way he faces.
// (5 units - Link walks over to them, as after a stylus tap - and within 60 degrees of his facing)
constexpr double kReach = 5.0 * 4096, kReachCos = 0.5;
constexpr uint32_t kWorldToScreen = 0x01FFE468; // ITCM: a point of the world -> touch-screen pixels
// PlayerControl's fields (include/Player/PlayerControl.hpp, TouchControl.hpp).
constexpr uint32_t kTouchDist = 0x58, kTouchDuration = 0x60, kTouchFastTime = 0x64, kTouchAngle = 0x6A;
constexpr uint32_t kRun = 0x5F0000, kWalk = 0x060000;  // the stylus's distance from Link (q12): far = run
constexpr int kNear = 0x1E;                            // A: a touch this many pixels in front of Link

constexpr uint32_t kDpad = ntr::KeyUp | ntr::KeyDown | ntr::KeyLeft | ntr::KeyRight;

bool g_active = false;
float g_stick_x = 0, g_stick_y = 0;  // the analog stick, when pushed past kStickDead (else 0 0)
constexpr float kStickDead = 0.25f, kStickWalk = 0.6f;
bool g_debug = std::getenv("PH_PAD_DEBUG") != nullptr;  // (A's presses and taps in the log)
uint32_t g_held = 0;
uint64_t g_frame = 0;
constexpr int kTapFrames = 4;  // A's tap in front of Link: this many frames
int g_tap_x = 0, g_tap_y = 0, g_tap_frames = 0;
int g_link_x = -1, g_link_y = -1;  // Link on the touch screen, each frame he can move
uint64_t g_pressed_at[16] = {};  // frame each button was last pressed

// Each hook takes a press once (a press may land on a frame the game does not look): pressed in the last few frames
// and not taken by this hook yet.
enum Site { kSlash, kRoll, kInteract, kDialog, kSites };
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

// The D-pad's way as the game's angle (0 down, 0x4000 right, 0x8000 up, 0xC000 left); -1: none.
int dpad_angle(uint32_t held) {
    switch (held & kDpad) {
        case ntr::KeyUp: return 0x8000;
        case ntr::KeyDown: return 0x0000;
        case ntr::KeyLeft: return 0xC000;
        case ntr::KeyRight: return 0x4000;
        case ntr::KeyUp | ntr::KeyRight: return 0x6000;
        case ntr::KeyDown | ntr::KeyRight: return 0x2000;
        case ntr::KeyUp | ntr::KeyLeft: return 0xA000;
        case ntr::KeyDown | ntr::KeyLeft: return 0xE000;
        default: return -1;
    }
}

// A call into the game from a hook, as a bl from `site` would make it (r0-r3, r12 and lr as the call leaves them).
void bl(NtrCpu* c, uint32_t site, uint32_t target) {
    R(14) = site + 4;
    ntr_call(c, target);
}

// A call into the game that leaves every register as it was (the hook's own extra work).
uint32_t call_kept(NtrCpu* c, uint32_t target, uint32_t r0, uint32_t r1 = 0, uint32_t r2 = 0, uint32_t r3 = 0,
                   uint32_t sp = 0) {
    uint32_t saved[16];
    std::memcpy(saved, c->r, sizeof saved);
    const uint32_t flags[5] = {c->n, c->z, c->c, c->v, c->q};
    R(0) = r0, R(1) = r1, R(2) = r2, R(3) = r3;
    if (sp) R(13) = sp;
    R(14) = saved[15];
    ntr_call(c, target);
    const uint32_t result = R(0);
    std::memcpy(c->r, saved, sizeof saved);
    c->n = flags[0], c->z = flags[1], c->c = flags[2], c->v = flags[3], c->q = flags[4];
    return result;
}

// An actor A can be for: not Ciela, nor something Link has thrown or shot.
bool aim_type(uint32_t t) {
    auto id = [](const char* s) { return uint32_t(s[0]) << 24 | uint32_t(s[1]) << 16 | uint32_t(s[2]) << 8 | uint32_t(s[3]); };
    static const uint32_t kSkip[] = {id("NULL"), id("NAVI"), id("FCNV"), id("WSNV"), id("PLDM"),
                                     id("ARRW"), id("BOMB"), id("BMTY")};
    for (uint32_t s : kSkip)
        if (t == s) return false;
    return t != 0;
}

// The actor A is for (its address in guest memory), or 0: the nearest in reach, the way Link faces.
uint32_t aim_actor(NtrCpu* c, int facing) {
    const uint32_t mgr = ntr_rd32(c, kActorManager);
    if (mgr < 0x02000000 || mgr >= 0x02400000) return 0;
    const uint32_t table = ntr_rd32(c, mgr + kActorTable);
    if (table < 0x02000000 || table >= 0x02400000) return 0;
    const uint32_t count = std::min<uint32_t>(ntr_rd32(c, mgr + kActorMaxIndex) + 1, ntr_rd16(c, mgr + kActorMax));
    const double lx = double(int32_t(ntr_rd32(c, kPlayerPos))), lz = double(int32_t(ntr_rd32(c, kPlayerPos + 8)));
    const double r = double(facing) * (6.283185307179586 / 65536.0), fx = std::sin(r), fz = std::cos(r);
    uint32_t best = 0;
    double best_score = 1e30;
    for (uint32_t i = 0; i < count && i < 1024; i++) {
        const uint32_t a = ntr_rd32(c, table + 4 * i);
        if (a < 0x02000000 || a >= 0x02400000) continue;
        const uint32_t type = ntr_rd32(c, a + kActorType);
        if (!aim_type(type)) continue;
        const double dx = double(int32_t(ntr_rd32(c, a + kActorPos))) - lx;
        const double dz = double(int32_t(ntr_rd32(c, a + kActorPos + 8))) - lz;
        const double d = std::hypot(dx, dz);
        const double size = double(int32_t(ntr_rd32(c, a + kActorHitboxSize)));
        if (d < 1.0 || d > 7.0 * 4096) continue;
        const double cosine = (dx * fx + dz * fz) / d, edge = d - std::max(0.0, size);
        if (g_debug)
            std::fprintf(stderr, "pad: A sees %c%c%c%c at %.2f units (hitbox %.2f), %.0f degrees off\n",
                         char(type >> 24), char(type >> 16), char(type >> 8), char(type), d / 4096.0, size / 4096.0,
                         std::acos(std::clamp(cosine, -1.0, 1.0)) * 57.29577951308232);
        if (size <= 0 || edge > kReach || cosine < kReachCos) continue;
        const double score = edge * (2.0 - cosine);  // (near, and straight ahead, first)
        if (score < best_score) best_score = score, best = a;
    }
    return best;
}

// The map's camera's angle around the vertical (the D-pad's directions are the screen's).
int camera_angle(NtrCpu* c) {
    const uint32_t holder = ntr_rd32(c, kCameraHolder);
    if (!holder) return 0;
    const uint32_t camera = call_kept(c, A->camera_get, holder);
    return camera ? int(int16_t(ntr_rd16(c, camera + 0x200 + 0x26))) : 0;
}

}  // namespace

void set_release(bool europe) { A = europe ? &kEur : &kUsa; }
void set_active(bool on) { g_active = on; }
void set_debug(bool on) { g_debug = on; }
bool debug() { return g_debug; }

bool link_on_screen(int& x, int& y) {
    if (g_link_x < 0) return false;
    x = g_link_x, y = g_link_y;
    return true;
}

bool tap(int& x, int& y) {
    if (g_tap_frames <= 0) return false;
    if (g_debug && g_tap_frames == kTapFrames) std::fprintf(stderr, "pad: A taps %d,%d\n", g_tap_x, g_tap_y);
    g_tap_frames--;
    x = g_tap_x, y = g_tap_y;
    return true;
}

void set_stick(float x, float y) {
    const bool pushed = std::hypot(x, y) > kStickDead;
    g_stick_x = pushed ? x : 0.0f, g_stick_y = pushed ? y : 0.0f;
}

void set_buttons(uint32_t held, uint32_t pressed) {
    g_frame++;
    // (the stick pushed is a direction held, as the D-pad's nearest of eight ways)
    if (g_stick_x != 0 || g_stick_y != 0) {
        const float d = 0.38268343f * std::hypot(g_stick_x, g_stick_y);  // sin(22.5 degrees)
        if (g_stick_x < -d) held |= ntr::KeyLeft;
        if (g_stick_x > d) held |= ntr::KeyRight;
        if (g_stick_y < -d) held |= ntr::KeyUp;
        if (g_stick_y > d) held |= ntr::KeyDown;
    }
    g_held = held;
    if (g_debug && (pressed & ntr::KeyA))
        std::fprintf(stderr, "pad: A pressed (held %03x, active %d)\n", unsigned(held), g_active ? 1 : 0);
    for (int b = 0; b < 16; b++)
        if (pressed & (1u << b)) g_pressed_at[b] = g_frame;
}

}  // namespace ph::padhooks

using namespace ph::padhooks;

// The movement: after InitTouchMovement, the D-pad holds the stylus far that way (a run), or near with Y (a walk), as
// the screen shows it (the camera's angle added). Select held: the D-pad is the screens'.
extern "C" int ph_pad_move(NtrCpu* c) {
    if (!g_active) return 0;
    bl(c, A->move_site, A->init_touch_movement);
    // The stick's exact way (0 down the screen, 0x4000 right), else the D-pad's.
    const bool stick = g_stick_x != 0 || g_stick_y != 0;
    const int angle = stick ? int(std::lround(std::atan2(g_stick_x, g_stick_y) * (65536.0 / 6.283185307179586))) & 0xFFFF
                            : dpad_angle(g_held);
    if (angle < 0 || (g_held & ntr::KeySelect)) return 1;
    const uint32_t pc = R(4);
    const bool walk = (g_held & ntr::KeyY) || (stick && std::hypot(g_stick_x, g_stick_y) < kStickWalk);
    ntr_wr32(c, pc + kTouchDist, walk ? kWalk : kRun);
    ntr_wr16(c, pc + kTouchAngle, uint32_t(angle + camera_angle(c)) & 0xFFFF);
    ntr_wr16(c, pc + kTouchDuration, 0);
    ntr_wr16(c, pc + kTouchFastTime, 0);
    return 1;
}

// The sword: where the game finds no stroke of the stylus, B is one - a wide slash, or with the D-pad a long one.
extern "C" int ph_pad_slash(NtrCpu* c) {
    if (!g_active || !take(kSlash, ntr::KeyB)) return 0;  // (0: "mov r0, #0", no stroke)
    const uint32_t kind = (g_held & kDpad) ? 3 : 2;
    ntr_wr32(c, R(5), kind);  // *pCardinal
    R(0) = 1;
    return 1;
}

// The spin attack: Y + B held (or X) is the circle drawn around Link.
extern "C" int ph_pad_spin(NtrCpu* c) {
    if (!g_active) return 0;
    ntr_wr8(c, R(0) + 4, R(1) & 0xFF);
    const uint32_t yb = ntr::KeyY | ntr::KeyB;
    if ((g_held & yb) == yb || (g_held & ntr::KeyX)) ntr_wr32(c, R(0) + 4, 1);
    return 1;
}

// The roll: A with the D-pad held.
extern "C" int ph_pad_roll(NtrCpu* c) {
    if (!g_active) return 0;
    bl(c, A->roll_site, A->roll_check);
    if ((g_held & kDpad) && take(kRoll, ntr::KeyA)) R(0) = 1;
    return 1;
}

// A (without the D-pad): a touch just in front of Link, the way he faces - whoever or whatever is there.
extern "C" int ph_pad_interact(NtrCpu* c) {
    if (!g_active) return 0;
    const uint32_t pc = R(4);
    ntr_wr16(c, pc + 0x62, R(1) & 0xFFFF);  // (the instruction's own work)
    // Link on the touch screen, every frame (where an item's pointer starts): the game's own world-to-screen (its
    // arguments as its caller has them here).
    const uint32_t sp = R(13), out = sp - 0x20, point = sp - 0x30, call_sp = sp - 0x50;
    call_kept(c, kWorldToScreen, R(5), sp + 0x2C, out + 4, out, call_sp);
    int y = int(int16_t(ntr_rd16(c, out))), x = int(int16_t(ntr_rd16(c, out + 4)));
    if (x >= 0 && x < 256 && y >= 0 && y < 192) g_link_x = x, g_link_y = y;
    if ((g_held & kDpad) || !take(kInteract, ntr::KeyA)) return 1;
    if (g_debug) std::fprintf(stderr, "pad: A taken at the touch check\n");
    const int stored = int(ntr_rd16(c, kPlayerAngle)), cam = camera_angle(c);
    // Someone or something in reach the way he faces: a tap on them (on their middle, half a unit up).
    if (const uint32_t actor = aim_actor(c, stored)) {
        const uint32_t pos = actor + kActorPos;
        // (its hitbox's middle: the hitbox is that far above it; at most 2 units)
        const int32_t up = std::clamp(int32_t(ntr_rd32(c, actor + kActorHitbox + 4)), 1024, 8192);
        ntr_wr32(c, point, ntr_rd32(c, pos));
        ntr_wr32(c, point + 4, ntr_rd32(c, pos + 4) + uint32_t(up));
        ntr_wr32(c, point + 8, ntr_rd32(c, pos + 8));
        call_kept(c, kWorldToScreen, R(5), point, out + 4, out, call_sp);
        const int ty = int(int16_t(ntr_rd16(c, out))), tx = int(int16_t(ntr_rd16(c, out + 4)));
        if (tx >= 0 && tx < 256 && ty >= 0 && ty < 192) {
            if (g_debug) std::fprintf(stderr, "pad: A aims at an actor: link %d,%d -> touch %d,%d\n", x, y, tx, ty);
            g_tap_x = tx, g_tap_y = ty, g_tap_frames = kTapFrames;
            return 1;
        }
    }
    // Else: the way he faces, on the screen (his angle is the world's, the camera's angle in it); a step that way.
    // (Not the last touch's angle: after the analog stick, a stylus or a save state that is not where he looks.)
    const int a = (stored - cam) & 0xFFFF;
    // (exactly that way: 0 is down the screen, 0x4000 right)
    const double r = double(a) * (6.283185307179586 / 65536.0);
    const int dx = int(std::lround(std::sin(r) * kNear)), dy = int(std::lround(std::cos(r) * kNear));
    if (g_debug)
        std::fprintf(stderr, "pad: A at link %d,%d angle %04x camera %04x -> touch %d,%d\n", x, y, stored,
                     cam & 0xFFFF, x + dx, y + dy);
    // A tap there, on the touch screen itself, from the next frame (the game decides whom a touch is for before this
    // point of the frame, from the touch screen).
    g_tap_x = x + dx, g_tap_y = y + dy, g_tap_frames = kTapFrames;
    return 1;
}

// A message: A or B is a touch (its next page).
extern "C" int ph_pad_dialog(NtrCpu* c) {
    if (!g_active) return 0;
    R(1) = ntr_rd16(c, R(0) + 0x34);
    if (take(kDialog, ntr::KeyA | ntr::KeyB)) R(1) |= 1;
    return 1;
}
