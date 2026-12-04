// Android, dual-screen handhelds (AYN Thor, Ayaneo Pocket DS, a phone on HDMI): one DS screen on the phone's second
// display. Java (DualDisplay.java) shows a Presentation with a SurfaceView there and hands its surface over; the game
// thread draws into it with a second EGL window surface on SDL's own EGL display, config and context, so every
// texture and program of the renderer and the presenter is usable as it is. SDL3 on Android has one window only.
// (On the PC everything here is a no-op: no second display.)
#pragma once

#include <SDL3/SDL.h>

namespace ntr::second {

#ifdef __ANDROID__
// ---- the main thread / Java's UI thread ----
// The second display's surface (an ANativeWindow*, its reference handed over), or null when it goes away; null waits
// (up to half a second) until the game thread has stopped drawing into the old one, as surfaceDestroyed must.
void set_window(void* native_window, int width, int height);
// Which DS screen the second display shows: 0 the touch screen (the AYN Thor: its lower panel is Android's second
// display), 1 the top screen (devices whose lower panel is the main display, or a TV).
void set_shows(int layer_choice);
// A finger on the second display, in its surface's pixels.
void touch(float x, float y, bool down);

// ---- read by anyone ----
// The game thread draws into the second display now: the layout is split between the two displays.
bool active();
// The DS layer on the second display (0 top, 1 bottom) and its surface's size.
int layer();
void size(int& width, int& height);
// The finger on the second display (its pixels), if one is down.
bool finger(float& x, float& y);

// ---- the game thread, which owns SDL's context ----
// Takes up a new or lost surface, then makes the second surface current: true, its size in w, h; draw, then end().
bool begin(int& w, int& h);
// Shows what was drawn (its own swap, not waiting for that display's refresh) and makes SDL's window current again.
void end();
// The app goes to the background or the game ends: the EGL surface goes (the window is kept for later).
void release();
#else
inline void set_shows(int) {}
inline bool active() { return false; }
inline int layer() { return 1; }
inline void size(int& width, int& height) { width = height = 0; }
inline bool finger(float&, float&) { return false; }
inline bool begin(int&, int&) { return false; }
inline void end() {}
inline void release() {}
#endif

}  // namespace ntr::second
