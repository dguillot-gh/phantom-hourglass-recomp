// Spirit Tracks's own code that the recompiled game calls: the hooks of frontend/config/<code>/hooks.txt.
#pragma once

#include <cstdint>
#include <string>

namespace st {

// The game's own addresses the frontend uses, per release (zeldaret/st config/usa, eur, eur1).
struct Addresses {
    uint32_t os_irq_table;                  // OS_IRQTable (DTCM): the literal OS_IrqHandler loads
    uint32_t os_irq_handler_thread_switch;  // OS_IrqHandler_ThreadSwitch (ITCM): the LR OS_IrqHandler sets
    uint32_t oam_mgr_a, oam_mgr_b;          // the two OAM managers func_02009b18 is called with (st_text.cpp)
    uint32_t input_ptr;                     // the game's input (no longer read: the hooks take the player's buttons)
    uint32_t camera_yaw;                    // UnkStruct_027e09bc_0C::func_ov000_02078698 (st_stick.cpp)
    uint32_t camera_planes;                 // func_ov000_020764c0: the camera's view planes (st_camera_planes)
    // The native D-pad controls (st_pad.cpp): the return addresses of the calls they act at, and functions they call.
    uint32_t pad_move_ret;                  // func_ov017_020be44c's call of func_ov000_02096af4 (Link stops)
    uint32_t pad_action_ret;                // ov000 0x020888F0's call of 0x02088834 (a slash under way)
    uint32_t pad_by_ret;                    // func_ov017_020bcde8's call of func_ov102_0218323c
    uint32_t pad_by_fn;                     // func_ov102_0218323c
    uint32_t pad_a_hold_fn;                 // ov000 0x02070128 (stylus held, for an object)
    uint32_t pad_world_to_screen;           // UnkStruct_027e09bc_0C::func_01ffd43c (ITCM)
    uint32_t pad_touch_update;              // TouchControl::UpdateFlags
    uint32_t overlay_manager;               // gOverlayManager: the overlays loaded (st_actions.hpp, screen_of)
    uint32_t train_speed_preset;            // func_ov026_02102924: a TrainSpeedPreset by index (st_train_speed)
};
const Addresses& addresses();

// Picks the addresses for the release with this game code and ROM revision ("BKIE": USA; "BKIP" rev 0 or 1:
// Europe). False for any other.
bool select_release(const std::string& game_code, int revision = 0);

// A hook of hooks.txt by name, for the game module; null if there is none of that name.
void* find_hook(const char* name);

// Widescreen: the 3D drawn `extra` DS pixels wider on each side (0: 4:3). Set with the runtime's
// VideoSettings::wide_extra (the GPU and Compute renderers).
void set_wide_extra(int extra);

// The native D-pad controls (st_pad.cpp): on (Button actions, and the pointer not shown) or off (the game's own code).
void set_pad_active(bool on);
// The Button actions setting (the train's overdrive, st_train_speed: on also while the pointer is shown).
void set_pad_play(bool on);
// The player's buttons this frame (DS bits; set_stick's direction is added to them), before Layout takes the face buttons and
// the D-pad from the game (st_actions.hpp): the hooks read these. pad_held(): held (st_stick.cpp).
void set_buttons(uint32_t held, uint32_t pressed);
uint32_t pad_held();
// Link on the touch screen (DS pixels) as last seen on the field (st_pad_a_tap): where an item's pointer starts.
bool link_on_screen(int& x, int& y);
// Whether the player could move Link in the frame just run (st_pad_field); call once a frame, before the next runs.
bool link_free_frame();
// The pad's debug log (the pointer on / off, the blow): ST_PAD_DEBUG, or pad-debug.txt in the data folder.
void set_pad_debug(bool on);
bool pad_debug();

}  // namespace st
