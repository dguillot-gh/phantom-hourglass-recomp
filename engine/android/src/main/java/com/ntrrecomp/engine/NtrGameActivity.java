package com.ntrrecomp.engine;

import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ActivityInfo;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Bundle;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import org.libsdl.app.SDLActivity;

import java.io.File;

/**
 * The game: SDL runs the program (libmain.so, frontend/src/main.cpp) and the DS controls (DsPad) sit on top.
 * It runs in its own process (":game" in the manifest): SDL's native side starts once per process, so quitting ends
 * the process and the next Play starts a fresh one.
 */
public class NtrGameActivity extends SDLActivity {
    private GameConfig cfg;
    private DsPad pad;
    private GameMenu menu;
    private FpsBadge fps;
    private DualDisplay dual;  // one DS screen on a second display (dual-screen handhelds)

    private GameConfig config() {
        if (cfg == null) {
            final String gid = getIntent() != null ? getIntent().getStringExtra(EXTRA_GAME_ID) : null;
            cfg = GameRegistry.of(this).byId(gid);
        }
        return cfg;
    }

    /** The second display (the menu's setting). */
    DualDisplay dualDisplay() { return dual; }

    @Override
    protected String[] getLibraries() {
        // SDL3 is linked into libmain.so / libph_main.so / libst_main.so; the game module is loaded by main.
        return new String[] {config().mainLibName};
    }

    @Override
    protected String[] getArguments() {
        final GameConfig c = config();
        final File files = GameRegistry.filesDir(this, c);
        final SharedPreferences prefs = getSharedPreferences(c.prefsName, MODE_PRIVATE);
        // Android offers Software, OpenGL or Compute ("gpu" = hardware, "compute" = Compute when hardware). Earlier
        // builds kept "compute" equal to "gpu" at every launch, so existing installs keep the renderer they had.
        final boolean hardware = prefs.getBoolean("gpu", c.gpuDefault);
        final boolean compute = hardware && prefs.getBoolean("compute", true);
        final java.util.ArrayList<String> args = new java.util.ArrayList<>(java.util.Arrays.asList(
                new File(files, c.romRelPath).getAbsolutePath(),
                "--save-file", new File(files, c.saveRelPath).getAbsolutePath(),
                "--data-dir", files.getAbsolutePath(),
                "--renderer", compute ? "compute" : hardware ? "opengl" : "software",
                "--scale", String.valueOf(hardware ? Math.min(4, prefs.getInt("scale", 2)) : 1)));
        if (getIntent() != null && getIntent().getBooleanExtra(EXTRA_CONTINUE, false)) args.add("--continue");
        // Migrate (NtrLauncherActivity): a state made with another ROM, opened with that ROM and its own build.
        final int migrateSlot = getIntent() != null ? getIntent().getIntExtra(EXTRA_MIGRATE_SLOT, 0) : 0;
        if (migrateSlot > 0) {
            args.set(0, getIntent().getStringExtra(EXTRA_MIGRATE_ROM));
            args.addAll(java.util.Arrays.asList("--module", Migrate.module(files, c).getAbsolutePath(),
                    "--start-slot", String.valueOf(migrateSlot)));
        } else {
            final File mod = new File(files, "game/" + c.moduleLibName);
            if (mod.isFile()) {
                args.add("--module");
                args.add(mod.getAbsolutePath());
            }
        }
        if (getIntent() != null && getIntent().getBooleanExtra("fps_probe", false)) args.add("--fps-probe");
        // Benchmark (adb: am start ... --ez unpaced true --ei exit_after 1320): as fast as it goes, then quit; the
        // log says how long the frames took ("bench:").
        if (getIntent() != null && getIntent().getBooleanExtra("unpaced", false)) args.add("--unpaced");
        // Developer only, hidden (no setting in the app): adb am start ... --ez dev true (the test state library,
        // where the menu has it) and --es load_state <name in teststates/ or a path> (start from that state).
        if (getIntent() != null && (getIntent().getBooleanExtra("dev", false) || prefs.getBoolean("dev", false))) args.add("--dev");
        if (getIntent() != null && getIntent().getStringExtra("load_state") != null) {
            args.add("--load-state");
            args.add(getIntent().getStringExtra("load_state"));
        }
        if (getIntent() != null && getIntent().getIntExtra("exit_after", 0) > 0) {
            args.add("--exit-after-frames");
            args.add(String.valueOf(getIntent().getIntExtra("exit_after", 0)));
        }
        if (hardware && prefs.getBoolean("wide", false)) args.add("--wide");
        // A test, off by default (adb: am start ... --ez join_screens true): two-screen 3D shown joined.
        if (getIntent() != null && getIntent().getBooleanExtra("join_screens", false)) args.add("--join-screens");
        if (hardware && prefs.getInt("wide_mode", 1) == 2) args.add("--wide21");
        if (hardware && prefs.getInt("wide_mode", 1) == 3) args.add("--wide1610");
        final String[] textures = {"pixels", "smooth", "sharp", "xbr"};
        args.add("--textures");
        args.add(textures[Math.max(0, Math.min(3, prefs.getInt("textures", 0)))]);
        args.add("--fixes");
        args.add("0");
        args.add("--language");
        args.add(prefs.getString("language", "auto"));
        if (prefs.getBoolean("hd_text", false)) args.add("--hd-text");
        if (prefs.getBoolean("interpolate", false)) args.add("--interpolate");
        // Developer option (the launcher's Settings, Developer): the frame timing log in log.txt too (perf_log.hpp).
        if (prefs.getBoolean("perf_log", false)) args.add("--perf-log");
        return args.toArray(new String[0]);
    }

    /** Intent extra: which registered game to launch in suite builds. */
    static final String EXTRA_GAME_ID = "game_id";
    /** Intent extra: start from the resume state (the start screen's Continue). */
    static final String EXTRA_CONTINUE = "continue";
    /** Intent extras: Migrate (the slot made with another ROM, and that ROM). */
    static final String EXTRA_MIGRATE_SLOT = "migrate_slot", EXTRA_MIGRATE_ROM = "migrate_rom";

    /** The FPS counter on or off (the menu's switch). */
    void setFpsShown(boolean on) { if (fps != null) fps.setShown(on); }

    /** Portrait: the phone held upright with both screens stacked (the Rotate button and the menu's switch). */
    boolean portrait() { return getSharedPreferences(config().prefsName, MODE_PRIVATE).getBoolean("portrait", false); }

    void setPortrait(boolean on) {
        getSharedPreferences(config().prefsName, MODE_PRIVATE).edit().putBoolean("portrait", on).apply();
        applyOrientation();
        if (pad != null) pad.setScreen(on ? NativeInput.SCREEN_BOTH : NativeInput.SCREEN_TOUCH);
    }

    private void applyOrientation() {
        setRequestedOrientation(portrait() ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
                                           : ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
    }

    /** SDL sets the orientation from the window it makes (landscape): ours is the player's choice instead. */
    @Override
    public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        runOnUiThread(this::applyOrientation);
    }

    /** Ask for a display mode that is a whole multiple of 60 Hz while the game is on screen. The DS runs at ~60 fps;
     *  on a 90 Hz panel (adaptive phones go there while the screen is touched) a 60 fps game judders. The highest
     *  multiple of 60 is preferred (120 Hz: every frame shows for exactly two refreshes, and a frame that runs late
     *  waits only 8.3 ms, where a plain 60 Hz mode makes it wait a whole 16.7 ms); without one, the mode closest to
     *  60 Hz. Same resolution as the current mode; Android switches back when the game leaves the screen. */
    private void prefer60Hz() {
        if (Build.VERSION.SDK_INT < 23) return;
        android.view.Display display = getWindowManager().getDefaultDisplay();
        android.view.Display.Mode current = display.getMode(), best = null, closest = null;
        for (android.view.Display.Mode m : display.getSupportedModes()) {
            if (m.getPhysicalWidth() != current.getPhysicalWidth() || m.getPhysicalHeight() != current.getPhysicalHeight()) continue;
            float hz = m.getRefreshRate(), multiple = hz / 60f;
            boolean of60 = multiple >= 0.99f && Math.abs(multiple - Math.round(multiple)) < 0.01f;
            if (of60 && (best == null || hz > best.getRefreshRate())) best = m;
            if (closest == null || Math.abs(hz - 60f) < Math.abs(closest.getRefreshRate() - 60f)) closest = m;
        }
        if (best == null) best = closest;
        if (best == null) return;
        WindowManager.LayoutParams lp = getWindow().getAttributes();
        lp.preferredDisplayModeId = best.getModeId();
        getWindow().setAttributes(lp);
    }

    @Override
    protected void onCreate(Bundle state) {
        final GameConfig c = config();
        setRequestedOrientation(portrait() ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
                                           : ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        prefer60Hz();
        if (Build.VERSION.SDK_INT >= 28) {
            getWindow().getAttributes().layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        }
        super.onCreate(state);
        if (mLayout == null) return;  // SDL could not start (it is finishing)
        if (!new File(GameRegistry.filesDir(this, c), c.romRelPath).isFile()) {  // reached without a ROM: back to the launcher
            finish();
            return;
        }
        pad = new DsPad(this, c);
        mLayout.addView(pad, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
        final SharedPreferences prefs = getSharedPreferences(c.prefsName, MODE_PRIVATE);
        // The FPS counter, over the controls: a finger drags it anywhere.
        fps = new FpsBadge(this, prefs);
        mLayout.addView(fps, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        mLayout.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> fps.place());
        menu = new GameMenu(this, pad, prefs, c);
        pad.setMenu(menu);
        // The display choices kept from last time.
        NativeInput.nativeSetSmooth(prefs.getBoolean("smooth", false));
        NativeInput.nativeSetHdText(prefs.getBoolean("hd_text", false));
        NativeInput.nativeSetSubtitles(prefs.getBoolean("subtitles", false));
        NativeInput.nativeSetPadPlay(prefs.getBoolean("pad_play", true));
        // The Controls setting, and the touch controls back when the last controller goes away (Auto).
        NativeInput.nativeSetPadMode(prefs.getInt("pad_mode", 0));
        pad.setMode(prefs.getInt("pad_mode", 0));
        final InputManager inputs = (InputManager) getSystemService(INPUT_SERVICE);
        if (inputs != null) inputs.registerInputDeviceListener(new InputManager.InputDeviceListener() {
            @Override public void onInputDeviceAdded(int id) { }
            @Override public void onInputDeviceChanged(int id) { }
            @Override public void onInputDeviceRemoved(int id) {
                if (pad != null && !controllerConnected()) pad.controllerGone();
            }
        }, null);
        NativeInput.nativeSetPadMap(PadMap.parse(prefs.getString(PadMap.PREF, null)).toString());
        NativeInput.nativeSetFps(false);  // (the phone's counter is the FpsBadge, not drawn in the picture)
        setFpsShown(prefs.getBoolean("fps", false));
        NativeInput.nativeSetStretch(prefs.getBoolean("stretch", false));
        NativeInput.nativeSetStickMode(pad.stickMode());
        final int wideMode = prefs.getBoolean("wide", false) && prefs.getBoolean("gpu", c.gpuDefault)
                ? Math.max(1, Math.min(3, prefs.getInt("wide_mode", 1))) : 0;
        pad.setWide(wideMode);
        NativeInput.nativeSetWide(wideMode);
        if (portrait()) pad.setScreen(NativeInput.SCREEN_BOTH);
        dual = new DualDisplay(this, prefs);
        clearBarBackgrounds();
        hideSystemBars();
        final View decor = getWindow().getDecorView();
        decor.postDelayed(this::hideSystemBars, 500);
        decor.postDelayed(this::hideSystemBars, 1500);
        for (int ms : new int[] {2000, 4000, 7000}) decor.postDelayed(this::rehideIfCovered, ms);
        screenLog("start");
        decor.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (r - l != or - ol || b - t != ob - ot) screenLog("layout");
        });
        if (mSurface != null) {
            mSurface.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
                if (r - l != or - ol || b - t != ob - ot) screenLog("surface");
            });
        }
        if (Build.VERSION.SDK_INT >= 30) {
            decor.setOnApplyWindowInsetsListener((v, insets) -> {
                screenLog("insets");
                if (hasWindowFocus() && insets.isVisible(WindowInsets.Type.navigationBars())) {
                    v.removeCallbacks(rehide);
                    v.postDelayed(rehide, 2500);
                }
                return v.onApplyWindowInsets(insets);
            });
        }
    }

    private final Runnable rehide = this::hideSystemBars;

    /* What the screen did (for "Report a bug" from the game's menu): the display, the window, SDL's surface and the
     * system bars, at start and on every change. Kept in this process (the game's) only. */
    private static final StringBuilder SCREEN_LOG = new StringBuilder();
    private static final long T0 = android.os.SystemClock.uptimeMillis();

    static synchronized String screenLog() { return SCREEN_LOG.toString(); }

    @SuppressWarnings("deprecation")
    private void screenLog(String why) {
        final StringBuilder l = new StringBuilder();
        l.append(String.format(java.util.Locale.US, "%6.1f s %-8s", (android.os.SystemClock.uptimeMillis() - T0) / 1000.0, why));
        final android.util.DisplayMetrics real = new android.util.DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(real);
        l.append(" display ").append(real.widthPixels).append('x').append(real.heightPixels);
        final View decor = getWindow().getDecorView();
        l.append(", window ").append(decor.getWidth()).append('x').append(decor.getHeight());
        if (Build.VERSION.SDK_INT >= 30) {
            final android.graphics.Rect b = getWindowManager().getCurrentWindowMetrics().getBounds();
            l.append(" at ").append(b.toShortString());
        }
        if (mSurface != null) l.append(", surface ").append(mSurface.getWidth()).append('x').append(mSurface.getHeight());
        if (Build.VERSION.SDK_INT >= 30) {
            final WindowInsets in = decor.getRootWindowInsets();
            if (in != null) {
                l.append(", nav ").append(in.isVisible(WindowInsets.Type.navigationBars()) ? "shown " : "hidden ")
                        .append(in.getInsets(WindowInsets.Type.navigationBars()))
                        .append(", status ").append(in.isVisible(WindowInsets.Type.statusBars()) ? "shown" : "hidden")
                        .append(", taskbar-ish ").append(in.getInsets(WindowInsets.Type.tappableElement()));
            }
        }
        l.append(", ui flags 0x").append(Integer.toHexString(decor.getSystemUiVisibility()))
                .append(", window flags 0x").append(Integer.toHexString(getWindow().getAttributes().flags));
        if (isInMultiWindowMode()) l.append(", multi-window");
        if (hasWindowFocus()) l.append(", focused");
        synchronized (NtrGameActivity.class) {
            if (SCREEN_LOG.length() < 24 * 1024) SCREEN_LOG.append(l).append("\n");
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        hideSystemBars();
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (dual != null) dual.start();
    }

    @Override
    protected void onStop() {
        if (dual != null) dual.stop();  // (before SDL lets its own surface go)
        super.onStop();
    }

    @Override
    public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        screenLog(focused ? "focus" : "unfocus");
        if (focused) hideSystemBars();
        else if (pad != null) pad.releaseAll();
    }

    /* If a system bar does stay up, the picture shows through it: not a black strip over the bottom of the game. */
    @SuppressWarnings("deprecation")
    private void clearBarBackgrounds() {
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
        getWindow().setStatusBarColor(android.graphics.Color.TRANSPARENT);
        getWindow().setNavigationBarColor(android.graphics.Color.TRANSPARENT);
        if (Build.VERSION.SDK_INT >= 29) {
            getWindow().setStatusBarContrastEnforced(false);
            getWindow().setNavigationBarContrastEnforced(false);
        }
    }

    /* True while a system bar, or a window or surface smaller than the screen, still takes part of it. */
    @SuppressWarnings("deprecation")
    private boolean barsCover() {
        final android.util.DisplayMetrics real = new android.util.DisplayMetrics();
        getWindowManager().getDefaultDisplay().getRealMetrics(real);
        final View decor = getWindow().getDecorView();
        if (decor.getHeight() > 0 && (decor.getWidth() < real.widthPixels || decor.getHeight() < real.heightPixels))
            return true;
        if (mSurface != null && mSurface.getHeight() > 0
                && (mSurface.getWidth() < real.widthPixels || mSurface.getHeight() < real.heightPixels))
            return true;
        if (Build.VERSION.SDK_INT >= 30) {
            final WindowInsets in = decor.getRootWindowInsets();
            return in != null && in.isVisible(WindowInsets.Type.navigationBars());
        }
        return false;
    }

    /* The bars shown and hidden again (what turning the screen does) while one still covers part of the screen. */
    @SuppressWarnings("deprecation")
    private void rehideIfCovered() {
        if (isFinishing() || !hasWindowFocus() || isInMultiWindowMode() || !barsCover()) return;
        screenLog("covered");
        android.util.Log.i(config().logTagGame, "screen: still covered after the start: showing and hiding the bars again");
        if (Build.VERSION.SDK_INT >= 30) {
            final WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) c.show(WindowInsets.Type.systemBars());
        } else {
            getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
        getWindow().getDecorView().postDelayed(this::hideSystemBars, 150);
    }

    @SuppressWarnings("deprecation")
    private void hideSystemBars() {
        if (Build.VERSION.SDK_INT >= 30) {
            // The Android 11+ way: the old flags below alone don't always hide a large-screen taskbar.
            getWindow().setDecorFitsSystemWindows(false);
            final WindowInsetsController c = getWindow().getInsetsController();
            if (c != null) {
                c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                c.hide(WindowInsets.Type.systemBars());
            }
        }
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY |
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION |
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    /* A gamepad or keyboard drives the game through SDL; the touch controls step aside until the screen is touched.
     * Select + Start (either first) opens or closes the menu, as on PC; while it is open the controller drives it. */
    private boolean startDown, selectDown;
    private int menuStickDirection;  // the stick's or hat's last direction in the menu (-1, 0, +1)

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        final boolean controller = fromController(event);
        if (pad != null && event.getKeyCode() != KeyEvent.KEYCODE_BACK && controller) pad.hideForController();
        if (controller && menu != null) {
            final int key = event.getKeyCode();
            final boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
            final boolean start = key == KeyEvent.KEYCODE_BUTTON_START, select = key == KeyEvent.KEYCODE_BUTTON_SELECT;
            if (start) startDown = down;
            if (select) selectDown = down;
            if (down && event.getRepeatCount() == 0 && ((start && selectDown) || (select && startDown))) {
                if (menu.isOpen()) menu.close();
                else menu.open();
                return super.dispatchKeyEvent(event);
            }
            if (key == KeyEvent.KEYCODE_BUTTON_THUMBL && down && event.getRepeatCount() == 0 && !menu.isOpen() && pad != null)
                pad.swapScreens();  // L3: the other screen, as on PC
            if (menu.isOpen()) {
                // (key ups still reach the game too, so a button held when the menu opened is let go there)
                if (!down) super.dispatchKeyEvent(event);
                if (start || select) return true;
                return menu.onControllerKey(event);
            }
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        if (pad != null && event.isFromSource(InputDevice.SOURCE_JOYSTICK)) pad.hideForController();
        if (menu != null && menu.isOpen() && event.isFromSource(InputDevice.SOURCE_JOYSTICK)) {
            final float y = Math.abs(event.getAxisValue(MotionEvent.AXIS_HAT_Y)) > 0.5f
                    ? event.getAxisValue(MotionEvent.AXIS_HAT_Y) : event.getAxisValue(MotionEvent.AXIS_Y);
            final float x = Math.abs(event.getAxisValue(MotionEvent.AXIS_HAT_X)) > 0.5f
                    ? event.getAxisValue(MotionEvent.AXIS_HAT_X) : event.getAxisValue(MotionEvent.AXIS_X);
            final float v = Math.abs(y) >= Math.abs(x) ? y : x;
            final int direction = v > 0.5f ? 1 : v < -0.5f ? -1 : 0;
            if (direction != menuStickDirection) {
                menuStickDirection = direction;
                menu.onControllerMove(direction);
            }
            return true;
        }
        return super.dispatchGenericMotionEvent(event);
    }

    /** A gamepad or joystick is connected (a handheld's own controls count). */
    private static boolean controllerConnected() {
        for (int id : InputDevice.getDeviceIds()) {
            final InputDevice d = InputDevice.getDevice(id);
            if (d == null || d.isVirtual()) continue;
            final int s = d.getSources();
            if ((s & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                    || (s & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) return true;
        }
        return false;
    }

    private static boolean fromController(KeyEvent event) {
        if (event.isFromSource(InputDevice.SOURCE_GAMEPAD) || event.isFromSource(InputDevice.SOURCE_JOYSTICK)) return true;
        final InputDevice device = event.getDevice();
        return device != null && !device.isVirtual() && device.getKeyboardType() == InputDevice.KEYBOARD_TYPE_ALPHABETIC;
    }

    /** Quit: the resume state first (Continue on the start screen), waiting for it up to a few seconds. */
    private void quitWithResume() {
        quitWithResume(this::finish);
    }

    /** A video change that needs a fresh game (a GPU renderer or width): the resume state, then this process ends
     *  and the start screen continues from it at once, with the new settings. */
    void restartWithResume() {
        quitWithResume(() -> {
            startActivity(new Intent(this, config().launcherActivityClass).putExtra(NtrLauncherActivity.EXTRA_RELAUNCH, true)
                    .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP));
            finish();
        });
    }

    private void quitWithResume(Runnable then) {
        NativeInput.nativeRequestResume();
        new Thread(() -> {
            final long until = System.currentTimeMillis() + 6000;
            while (!NativeInput.nativeResumeDone() && System.currentTimeMillis() < until) {
                try {
                    Thread.sleep(30);
                } catch (InterruptedException e) {
                    break;
                }
            }
            runOnUiThread(then);
        }).start();
    }

    /** Back asks first: a stray swipe must not end the game. The save is on disk already (the game writes it). */
    @Override
    public void onBackPressed() {
        if (menu != null && menu.isOpen()) {  // Back closes the menu first
            menu.close();
            return;
        }
        if (pad != null && pad.isEditing()) {  // and the layout editor (keeping what was moved)
            pad.stopEditing();
            return;
        }
        if (pad != null) pad.releaseAll();
        new AlertDialog.Builder(this)
                .setTitle("Quit " + config().shortTitle + "?")
                // (A migration (Migrate in the launcher) writes no Continue point: only the in-game save carries over.)
                .setMessage(getIntent() != null && getIntent().getIntExtra(EXTRA_MIGRATE_SLOT, 0) > 0
                        ? "Did you save in the game (Menu, Save)? That save is what carries over to your current ROM: "
                          + "Start game loads it. (No Continue point is kept from this migration.)"
                        : "Continue on the start screen picks up from here next time. (The game's own save "
                          + "holds only what you saved in the game.)")
                .setPositiveButton("Quit", (d, w) -> quitWithResume())
                .setNegativeButton("Keep playing", null)
                .show();
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        if (isFinishing()) System.exit(0);  // a fresh process for the next game
    }
}
