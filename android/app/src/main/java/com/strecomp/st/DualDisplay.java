package com.strecomp.st;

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
 * The setting ("second_display": 0 off, 1 the touch screen there, 2 the top screen there) is the menu's: on the AYN
 * Thor the lower, touch-capable panel is Android's second display (touch screen there); on devices whose lower panel
 * is the main display, or on a TV, the top screen goes there. A finger on the second display is the stylus when it
 * shows the touch screen. When the display goes (unplugged, the lid closed) the game shows one screen again.
 */
final class DualDisplay implements DisplayManager.DisplayListener {
    static final String PREF = "second_display";
    static final int OFF = 0, SHOWS_TOUCH = 1, SHOWS_TOP = 2;

    private final Activity activity;
    private final SharedPreferences prefs;
    private final DisplayManager displays;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private Screen screen;     // the Presentation shown, or null
    private boolean started;   // the game is on screen (between onStart and onStop)

    DualDisplay(Activity activity, SharedPreferences prefs) {
        this.activity = activity;
        this.prefs = prefs;
        this.displays = (DisplayManager) activity.getSystemService(Context.DISPLAY_SERVICE);
    }

    static int mode(SharedPreferences prefs) { return Math.max(OFF, Math.min(SHOWS_TOP, prefs.getInt(PREF, OFF))); }

    /** A display other than the game's own that a Presentation can go on, switched on; null if none. */
    Display findDisplay() {
        if (displays == null) return null;
        final Display own = activity.getWindowManager().getDefaultDisplay();
        for (Display d : displays.getDisplays(DisplayManager.DISPLAY_CATEGORY_PRESENTATION)) {
            if (d.getDisplayId() == own.getDisplayId() || !d.isValid() || d.getState() == Display.STATE_OFF) continue;
            return d;
        }
        return null;
    }

    /** A short description of the second display found, for the menu (null: none). */
    String describe() {
        final Display d = findDisplay();
        if (d == null) return null;
        final android.graphics.Point size = new android.graphics.Point();
        d.getRealSize(size);
        return d.getName() + ", " + size.x + "×" + size.y;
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

    /** The setting changed (the menu). */
    void update() {
        StInput.nativeSetSecondShows(mode(prefs) == SHOWS_TOP ? StInput.SCREEN_TOP : StInput.SCREEN_TOUCH);
        if (!started || mode(prefs) == OFF) {
            dismiss();
            return;
        }
        final Display d = findDisplay();
        if (screen != null && (d == null || screen.getDisplay().getDisplayId() != d.getDisplayId())) dismiss();
        if (screen == null && d != null) {
            final Screen s = new Screen(activity, d);
            s.setOnDismissListener(x -> {
                if (screen == s) screen = null;
            });
            try {
                s.show();
                screen = s;
            } catch (WindowManager.InvalidDisplayException e) {  // (the display went meanwhile)
                screen = null;
            }
        }
    }

    private void dismiss() {
        if (screen == null) return;
        final Screen s = screen;
        screen = null;
        s.dismiss();  // (its surfaceDestroyed takes the surface away from the game first)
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
                    StInput.nativeSecondTouch(e.getX(0), e.getY(0), true);
                    break;
                case MotionEvent.ACTION_UP:
                case MotionEvent.ACTION_CANCEL:
                    StInput.nativeSecondTouch(e.getX(0), e.getY(0), false);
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
            StInput.nativeSetSecondWindow(holder.getSurface(), width, height);
        }

        @Override
        public void surfaceDestroyed(SurfaceHolder holder) {
            StInput.nativeSecondTouch(0, 0, false);
            StInput.nativeSetSecondWindow(null, 0, 0);  // (returns once the game no longer draws into it)
        }
    }
}
