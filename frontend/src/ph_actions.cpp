#include "ph_actions.hpp"

#include <algorithm>
#include <cmath>

#include "ntr/runtime.hpp"

namespace ph::actions {
namespace {

// AZEE (USA) and AZEP (Europe) alike (zeldaret/ph config/{usa,eur}/arm9/dtcm/symbols.txt).
constexpr uint32_t kPlayerControl = 0x027E0FB8;  // PlayerControl* gPlayerControl
constexpr uint32_t kPlayerPos = 0x027E0F94;      // Vec3p gPlayerPos (q12: 4096 = 1 unit)
constexpr uint32_t kPlayerAngle = 0x027E0FAC;    // u16 gPlayerAngle: Link's facing (0 down, 0x4000 right)
constexpr uint32_t kMessageManager = 0x027E0C68; // MessageManager gMessageManager; +4 mUnk_04: halts the game
// PlayerControl's fields (include/Player/PlayerControl.hpp, TouchControl.hpp).
constexpr uint32_t kTouchX = 0x10, kTouchY = 0x14;  // s32, DS pixels
constexpr uint32_t kTouchDist = 0x58;               // q20 (4096 = 1 pixel): from the touch to Link
constexpr uint32_t kTouchAngle = 0x6A;              // s16, the way from Link to the touch (as ph_stick found)
constexpr uint32_t kMoveAllowed = 0x7C;             // u8 mUnk_7c

constexpr uint32_t kDpad = ntr::KeyUp | ntr::KeyDown | ntr::KeyLeft | ntr::KeyRight;
constexpr float kWalk = 0.45f;       // Y + D-pad: the stick pushed this far (a walk)
constexpr float kStickWay = 0.35f;   // the analog stick past this: "a direction" for A and B
constexpr int32_t kMoved = 0x400;    // Link moved more than this (a quarter unit) since measured: measure again
constexpr float kTau = 6.2831853f;

bool in_ram(uint32_t a) { return a >= 0x02000000u && a < 0x02400000u; }
int16_t s16_at(const Peek& peek, uint32_t a) { return int16_t(peek(a & ~3u) >> (8 * (a & 2u))); }

}  // namespace

bool move_allowed(const Peek& peek) {
    const uint32_t pc = peek(kPlayerControl);
    return in_ram(pc) && (peek(pc + kMoveAllowed) & 0xFF) != 0;
}

bool message_open(const Peek& peek) { return (peek(kMessageManager + 4) & 0xFF) != 0; }

Play Layout::step(uint32_t held, uint32_t pressed, float stick_x, float stick_y, bool free, bool message) {
    Play p;
    p.held = held, p.pressed = pressed;
    if (!free) {  // menus, cutscenes, talk: the buttons as the DS's; A also turns a message's page
        select_down_ = false, select_tap_ = 0;
        if (message && (pressed & ntr::KeyA)) {
            p.act = Act::Advance;
            p.held &= ~ntr::KeyA, p.pressed &= ~ntr::KeyA;
        }
        return p;
    }
    // Select: held, it lends the D-pad its own screens; let go without the D-pad, it is the Collection (a tap).
    const bool select = held & ntr::KeySelect;
    if (select && !select_down_) select_down_ = true, select_used_ = false;
    if (select && (held & kDpad)) select_used_ = true;
    if (!select && select_down_) {
        select_down_ = false;
        if (!select_used_) select_tap_ = 4;
    }
    p.held &= ~ntr::KeySelect, p.pressed &= ~ntr::KeySelect;
    if (select_tap_ > 0) {
        p.held |= ntr::KeySelect;
        if (select_tap_ == 4) p.pressed |= ntr::KeySelect;
        select_tap_--;
    }
    if (!select) {  // the D-pad moves Link
        const float dx = float(!!(held & ntr::KeyRight)) - float(!!(held & ntr::KeyLeft));
        const float dy = float(!!(held & ntr::KeyDown)) - float(!!(held & ntr::KeyUp));
        if (dx != 0 || dy != 0) {
            const float len = std::hypot(dx, dy), mag = (held & ntr::KeyY) ? kWalk : 1.0f;
            p.move_x = dx / len * mag, p.move_y = dy / len * mag;
        }
        p.held &= ~kDpad, p.pressed &= ~kDpad;
    }
    // "A direction": the D-pad's, else the analog stick's.
    float wx = p.move_x, wy = p.move_y;
    if (wx == 0 && wy == 0 && std::hypot(stick_x, stick_y) > kStickWay) wx = stick_x, wy = stick_y;
    if (wx != 0 || wy != 0) {
        const float len = std::hypot(wx, wy);
        wx /= len, wy /= len;
    }
    const bool way = wx != 0 || wy != 0;
    const bool y_held = held & ntr::KeyY;
    if (pressed & ntr::KeyX) p.act = Act::Spin;
    if (pressed & ntr::KeyB) p.act = y_held ? Act::Spin : way ? Act::Thrust : Act::Slash;
    if (pressed & ntr::KeyA) p.act = way ? Act::Roll : Act::Action;
    if (p.act == Act::Roll || p.act == Act::Thrust) p.dir_x = wx, p.dir_y = wy;
    p.held &= ~(ntr::KeyA | ntr::KeyB | ntr::KeyX | ntr::KeyY);
    p.pressed &= ~(ntr::KeyA | ntr::KeyB | ntr::KeyX | ntr::KeyY);
    return p;
}

void Strokes::start(Act act, float dir_x, float dir_y) {
    if (act == Act::None || busy()) return;
    act_ = act, dir_x_ = dir_x, dir_y_ = dir_y;
    phase_ = Phase::Gap, step_ = 0;
}

void Strokes::observe(const Peek& peek, bool touched_last, int last_tx, int last_ty) {
    if (!touched_last) return;
    const uint32_t pc = peek(kPlayerControl);
    if (!in_ram(pc)) return;
    const int gx = int(int32_t(peek(pc + kTouchX))), gy = int(int32_t(peek(pc + kTouchY)));
    if (gx < 0 || gx >= 256 || gy < 0 || gy >= 192 || std::abs(gx - last_tx) > 2 || std::abs(gy - last_ty) > 2) return;
    const float dist = float(int32_t(peek(pc + kTouchDist))) / 4096.0f;
    if (dist < 0 || dist > 400) return;
    const float a = float(s16_at(peek, pc + kTouchAngle)) * (kTau / 65536.0f);
    link_x_ = float(gx) - std::sin(a) * dist;  // (the angle points from Link to the touch)
    link_y_ = float(gy) - std::cos(a) * dist;
    link_wx_ = int32_t(peek(kPlayerPos)), link_wz_ = int32_t(peek(kPlayerPos + 8));
    measured_ = true;
}

bool Strokes::fresh(const Peek& peek) const {
    return measured_ && std::abs(int32_t(peek(kPlayerPos)) - link_wx_) <= kMoved &&
           std::abs(int32_t(peek(kPlayerPos + 8)) - link_wz_) <= kMoved;
}

void Strokes::plan() {
    const float lx = std::clamp(link_x_, 8.0f, 248.0f), ly = std::clamp(link_y_, 8.0f, 184.0f);
    float dx = dir_x_, dy = dir_y_;
    if (dx == 0 && dy == 0) dx = face_x_, dy = face_y_;
    const float px = -dy, py = dx;  // across the way
    auto at = [&](int i, float x, float y) { pts_[i][0] = x, pts_[i][1] = y; };
    switch (act_) {
        case Act::Action:  // a touch just in front of Link: whoever or whatever is there
            frames_ = 4;
            for (int i = 0; i < frames_; i++) at(i, lx + face_x_ * 18, ly + face_y_ * 18);
            break;
        case Act::Advance:  // a message: a touch away from its choices
            frames_ = 3;
            for (int i = 0; i < frames_; i++) at(i, 16, 96);
            break;
        case Act::Slash: {  // a quick stroke across Link (alternate sides)
            frames_ = 5;
            const float s = slash_left_ ? -1.0f : 1.0f;
            slash_left_ = !slash_left_;
            for (int i = 0; i < frames_; i++) {
                const float t = -32 + 64 * float(i) / float(frames_ - 1);
                at(i, lx + face_x_ * 12 + px * t * s, ly + face_y_ * 12 + py * t * s);
            }
            break;
        }
        case Act::Thrust:  // a quick stroke out from Link
            frames_ = 5;
            for (int i = 0; i < frames_; i++) {
                const float r = 10 + 54 * float(i) / float(frames_ - 1);
                at(i, lx + dx * r, ly + dy * r);
            }
            break;
        case Act::Spin: {  // a large circle around Link, a little over once
            frames_ = 14;
            const float a0 = std::atan2(face_x_, face_y_);
            for (int i = 0; i < frames_; i++) {
                const float a = a0 + kTau * 1.15f * float(i) / float(frames_ - 1);
                at(i, lx + std::sin(a) * 34, ly + std::cos(a) * 34);
            }
            break;
        }
        case Act::Roll: {  // quick circles toward the screen's edge, that way
            frames_ = 16;
            const float cx = std::clamp(lx + dx * 64, 16.0f, 240.0f), cy = std::clamp(ly + dy * 64, 16.0f, 176.0f);
            for (int i = 0; i < frames_; i++) {
                const float a = kTau * 2.0f * float(i) / float(frames_);
                at(i, cx + std::sin(a) * 10, cy + std::cos(a) * 10);
            }
            break;
        }
        default: frames_ = 0; break;
    }
}

bool Strokes::frame(const Peek& peek, bool touched_last, int last_tx, int last_ty, int& tx, int& ty) {
    observe(peek, touched_last, last_tx, last_ty);
    auto out = [&](float x, float y) {
        tx = std::clamp(int(std::lround(x)), 2, 253);
        ty = std::clamp(int(std::lround(y)), 2, 189);
        return true;
    };
    switch (phase_) {
        case Phase::Idle: return false;
        case Phase::Gap:  // the stylus up first, so the game sees a new touch (not the stick's, carried on)
            if (touched_last) return false;
            if (act_ != Act::Advance && !fresh(peek)) {
                phase_ = Phase::Probe, step_ = 0;
                return out(link_x_, link_y_);
            }
            [[fallthrough]];
        case Phase::Start: {
            const float a = float(peek(kPlayerAngle) & 0xFFFF) * (kTau / 65536.0f);
            face_x_ = std::sin(a), face_y_ = std::cos(a);
            plan();
            phase_ = Phase::Draw, step_ = 0;
            if (frames_ == 0) return phase_ = Phase::Idle, false;
            return out(pts_[0][0], pts_[0][1]);
        }
        case Phase::Probe:  // a touch on Link himself (does nothing), to know where he is
            if (++step_ < 2) return out(link_x_, link_y_);
            phase_ = Phase::ProbeUp, step_ = 0;
            return false;
        case Phase::ProbeUp:
            if (++step_ < 2) return false;
            phase_ = Phase::Start;
            return false;
        case Phase::Draw:
            if (++step_ < frames_) return out(pts_[step_][0], pts_[step_][1]);
            phase_ = Phase::Idle;
            return false;
    }
    return false;
}

}  // namespace ph::actions
