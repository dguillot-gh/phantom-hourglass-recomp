package com.phrecomp.ph;

import android.app.Activity;
import android.app.Presentation;
import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;

/**
 * Dual-screen handhelds (AYN Thor, Ayaneo Pocket DS, a dual-screen add-on, or a phone on a TV): one DS screen on
 * Android's second display, the other in the game's window. SDL has one window only, so the second display gets a
 * Presentation holding a SurfaceView, and the game thread draws into its surface with OpenGL ES
 * (frontend/src/second_display.cpp). The Presentation never takes focus: a gamepad's buttons stay with the game.
 *
 * Settings (the menu's Display tab, the start screen's Settings), shown only when there is a second display:
 * "dual_screen" (on by default; it only acts when a second display exists, so a phone with one screen is exactly as
 * before: no Presentation, no extra surface, the same layout), and "second_shows": 0 the DS touch screen there (the
 * AYN Thor, whose lower, touch-capable panel is Android's second display), 1 the top screen there (devices whose lower
 * panel is the main display, or a TV). A finger on the second display is the stylus when it shows the touch screen.
 * When the display goes (unplugged, the lid closed: switched off) the game shows one screen again. The displays found
 * go to log.txt (and the bug report) for testers. (Detection and flags as in bhuiyah's FF recomp Android ports.)
 */
final class DualDisplay implements DisplayManager.DisplayListener {
    static final String PREF_ON = "dual_screen", PREF_SHOWS = "second_shows";
    static final int SHOWS_TOUCH = 0, SHOWS_TOP = 1;

    private final Activity activity;
    private final SharedPreferences prefs;
    private final DisplayManager displays;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private Screen screen;     // the Presentation shown, or null
    private boolean started;   // the game is on screen (between onStart and onStop)
    private String logged;     // the display list last written to the log

    DualDisplay(Activity activity, SharedPreferences prefs) {
        this.activity = activity;
        this.prefs = prefs;
        this.displays = (DisplayManager) activity.getSystemService(Context.DISPLAY_SERVICE);
    }

    static boolean enabled(SharedPreferences prefs) { return prefs.getBoolean(PREF_ON, true); }

    static int shows(SharedPreferences prefs) { return prefs.getInt(PREF_SHOWS, SHOWS_TOUCH) == SHOWS_TOP ? SHOWS_TOP : SHOWS_TOUCH; }

    private static int ownDisplayId(Context c) {
        final WindowManager wm = (WindowManager) c.getSystemService(Context.WINDOW_SERVICE);
        return wm != null ? wm.getDefaultDisplay().getDisplayId() : Display.DEFAULT_DISPLAY;
    }

    /** A presentation display other than the app's own (the Ayaneo Pocket DS also lists its main screen as one),
     *  switched on; null if none. */
    static Display findDisplay(Context c) {
        final DisplayManager dm = (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
        if (dm == null) return null;
        final int own = ownDisplayId(c);
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
            if (d.getDisplayId() == own || !d.isValid() || d.getState() == Display.STATE_OFF) continue;
            return d;
        }
        return null;
    }

    private static String describe(Display d) {
        final android.graphics.Point size = new android.graphics.Point();
        d.getRealSize(size);
        return d.getName() + " " + size.x + "×" + size.y;
    }

    /** The second display found, for the settings ("AYN ... 1080×1240"; null: none). */
    static String found(Context c) {
        final Display d = findDisplay(c);
        return d != null ? describe(d) : null;
    }

    /** Every display Android lists, one line (for the log and the bug report). */
    static String list(Context c) {
        final DisplayManager dm = (DisplayManager) c.getSystemService(Context.DISPLAY_SERVICE);
        if (dm == null) return "no DisplayManager";
        final StringBuilder b = new StringBuilder();
        final int own = ownDisplayId(c);
        java.util.Set<Integer> presentation = new java.util.HashSet<>();
        for (Display d : dm.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) presentation.add(d.getDisplayId());
        for (Display d : dm.getDisplays()) {
            if (b.length() > 0) b.append("; ");
            b.append('#').append(d.getDisplayId()).append(' ').append(describe(d))
                    .append(String.format(java.util.Locale.US, " %.0f Hz", d.getRefreshRate()))
                    .append(d.getState() == Display.STATE_OFF ? " off" : "")
                    .append(d.getDisplayId() == own ? " (the game's)" : "")
                    .append(presentation.contains(d.getDisplayId()) ? " (presentation)" : "");
        }
        return b.toString();
    }

    void start() {
        started = true;
        if (displays != null) displays.registerDisplayListener(this, handler);
        update();
    }

    void stop() {
        started = false;
        if (displays != null) displays.unregisterDisplayListener(this);
        dismiss();
    }

    private void log(String line) {
        try {
            PhInput.nativeSecondLog(line);
        } catch (UnsatisfiedLinkError e) {
            android.util.Log.i("DualDisplay", line);
        }
    }

    /** A setting or a display changed. With no second display (or the setting off) nothing is shown or drawn. */
    void update() {
        final String all = list(activity);
        if (!all.equals(logged)) {
            logged = all;
            log("displays: " + all);
        }
        PhInput.nativeSetSecondShows(shows(prefs) == SHOWS_TOP ? PhInput.SCREEN_TOP : PhInput.SCREEN_TOUCH);
        final Display d = started && enabled(prefs) ? findDisplay(activity) : null;
        if (screen != null && (d == null || screen.getDisplay().getDisplayId() != d.getDisplayId())) dismiss();
        if (screen == null && d != null) {
            final Screen s = new Screen(activity, d);
            s.setOnDismissListener(x -> {
                if (screen == s) screen = null;
            });
            try {
                s.show();
                screen = s;
                log("second display: on #" + d.getDisplayId() + " " + describe(d) + ", showing the "
                        + (shows(prefs) == SHOWS_TOP ? "top screen" : "touch screen"));
            } catch (WindowManager.InvalidDisplayException e) {  // (the display went meanwhile)
                screen = null;
                log("second display: could not show on #" + d.getDisplayId() + ": " + e.getMessage());
            }
        }
    }

    private void dismiss() {
        if (screen == null) return;
        final Screen s = screen;
        screen = null;
        s.dismiss();  // (its surfaceDestroyed takes the surface away from the game first)
        log("second display: off");
    }

    @Override
    public void onDisplayAdded(int displayId) { update(); }

    @Override
    public void onDisplayRemoved(int displayId) {
        if (screen != null && screen.getDisplay().getDisplayId() == displayId) dismiss();
        update();
    }

    @Override
    public void onDisplayChanged(int displayId) {
        // A lid closed may only switch the display off (STATE_OFF) without removing it: off is gone.
        update();
    }

    /** The second display's content: a surface the game draws into, and its touches. */
    private static final class Screen extends Presentation implements SurfaceHolder.Callback {
        Screen(Context context, Display display) { super(context, display); }

        @Override
        protected void onCreate(Bundle state) {
            super.onCreate(state);
            getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                    | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            final SurfaceView view = new SurfaceView(getContext());
            view.getHolder().addCallback(this);
            view.setOnTouchListener(Screen::touch);
            setContentView(view);
            hideBars(getWindow().getDecorView());
        }

        @SuppressWarnings("deprecation")
        private static void hideBars(View decor) {
            decor.setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }

        /** The first finger down is the stylus (in the surface's pixels; the game maps it onto the touch screen). */
        private static boolean touch(View v, MotionEvent e) {
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                case MotionEvent.ACTION_MOVE:
                    PhInput.nativeSecondTouch(e.getX(0), e.getY(0), true);
                    break;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    PhInput.nativeSecondTouch(e.getX(0), e.getY(0), false);
                    break;
                default:
                    break;
            }
            return true;
        }

        @Override
        public void surfaceCreated(SurfaceHolder holder) { }

        @Override
        public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            PhInput.nativeSetSecondWindow(holder.getSurface(), width, height);
        }

        @Override
        public void surfaceDestroyed(SurfaceHolder holder) {
            PhInput.nativeSecondTouch(0, 0, false);
            PhInput.nativeSetSecondWindow(null, 0, 0);  // (returns once the game no longer draws into it)
        }
    }
}
