package com.phrecomp.ph;

/** Calls from the on-screen pad into the game (frontend/src/android_bridge.cpp). Safe from the UI thread. */
public final class PhInput {
    private PhInput() {}

    /* DS buttons (the KEYINPUT bit order the runtime uses, X and Y after L). */
    public static final int A = 1, B = 1 << 1, SELECT = 1 << 2, START = 1 << 3, RIGHT = 1 << 4, LEFT = 1 << 5,
            UP = 1 << 6, DOWN = 1 << 7, R = 1 << 8, L = 1 << 9, X = 1 << 10, Y = 1 << 11;

    /* Screens the game can show (frontend Layout). */
    public static final int SCREEN_TOUCH = 0, SCREEN_TOP = 1, SCREEN_BOTH = 2;

    /** Every DS button held on the pad now. */
    public static native void nativeSetButtons(int held);

    /** The Mic button: while on, the microphone hears blowing. */
    public static native void nativeSetMic(boolean on);
    /** Plays the bundled blow sample while held. */
    public static native void nativeSetMicSample(boolean on);

    /** The Lid button: the DS closed (on) or open. */
    public static native void nativeSetLid(boolean closed);

    /** Which screen(s) to show: SCREEN_TOUCH, SCREEN_TOP or SCREEN_BOTH. */
    public static native void nativeShowScreen(int screen);

    /** The minimap's rectangle in the window, in pixels (w 0: no minimap): the screen not shown is drawn there. */
    public static native void nativeSetMap(int x, int y, int w, int h);

    /** The game shows no HUD now (a cutscene): the minimap is not drawn, nor its frame. */
    public static native boolean nativeMapHidden();

    /** How far up (pixels, negative) the minimap is drawn this frame: a text box is under its place. */
    public static native int nativeMapOffset();

    /** The picture filter: smooth (on) or sharp pixels (off). */
    public static native void nativeSetSmooth(boolean on);

    /** Render dialogue text with a smooth vector font at screen resolution. */
    public static native void nativeSetHdText(boolean on);

    /** Top text on touch: with only the touch screen shown, the top screen's dialogue as subtitles on it. */
    public static native void nativeSetSubtitles(boolean on);

    /** The pad editor's controller map (PadMap's text: the gamepad button each DS button is). */
    public static native void nativeSetPadMap(String map);

    /** Button actions: Link's sword, roll and talk on the controller and on-screen buttons. */
    public static native void nativeSetPadPlay(boolean on);
    /** The Controls setting: 0 Auto, 1 Controller, 2 Touch (DsPad.setMode). */
    public static native void nativeSetPadMode(int mode);

    /** The FPS counter in the corner of the picture. */
    public static native void nativeSetFps(boolean on);

    /** The game's frames per second over the last second. */
    public static native float nativeGameFps();

    /** Where the FPS counter sits on the picture: 0 top left, 1 top right, 2 bottom left, 3 bottom right. */
    public static native void nativeSetFpsCorner(int corner);

    /** The picture stretched over the whole screen (on), or at the DS's shape with bars beside it (off). */
    public static native void nativeSetStretch(boolean on);

    /** Developer option, for testing only: the game runs as fast as it can (no 60 fps limit) and without sound.
     *  Not saved: every start of the app is paced again (unpacedOn mirrors it for the menu). */
    public static native void nativeSetUnpaced(boolean on);
    static boolean unpacedOn;

    /** Developer mode (the launcher's Developer options; testing only): the menu's Dev rows, as on PC with --dev.
     *  Test states (files/teststates/*.state, labels from a .txt beside each), the warp (the next exit Link takes
     *  leads to course / map / entrance), the debug overlay, game speed (0 1x, 1 2x, 2 4x, 3 unpaced), pause and one
     *  frame step, and the debug state (files/states/debug.state). Not saved: the mirrors below start off each run. */
    public static native String[] nativeDevTestStates();
    public static native void nativeDevLoadTestState(int index);
    public static native String[] nativeDevWarpCourses();
    public static native void nativeDevWarpArm(int course, int map, int entrance);
    public static native void nativeDevWarpCancel();
    public static native String nativeDevWarpText();
    public static native void nativeDevSetOverlay(boolean on);
    public static native void nativeDevSetSpeed(int speed);
    public static native void nativeDevSetHold(boolean on);
    public static native void nativeDevStep();
    public static native void nativeDevDebugState(boolean load);
    static boolean devOverlay, devHold;
    static int devSpeed, devCourse, devMap, devEntrance;

    /** Save states: save to slot 1-12 (at the next moment the game allows, within a frame or two), or load one. The
     *  files are files/states/slot-NN.state, .png (both screens) and .txt (when). */
    public static native void nativeSaveState(int slot);
    public static native void nativeLoadState(int slot);

    /** Set the hardware renderer (GPU) and its internal resolution. Android requests Compute separately. */
    public static native void nativeSetVideo(boolean gpu, int scale);

    /** The GPU renderer could not start on this phone (the game is on the software one). */
    public static native boolean nativeGpuFailed();

    /** Request the Compute renderer; if unavailable, the runtime falls back to OpenGL (nativeComputeFailed). */
    public static native void nativeSetCompute(boolean on);

    public static native boolean nativeComputeFailed();

    /** The 3D's textures with the GPU renderer: 0 the DS's pixels, 1 smooth, 2 sharp (crisp, soft only between texels),
     *  3 xBR (the texels' edges redrawn as lines). */
    public static native void nativeSetTextures(int mode);

    /** The 3D at 60 fps: each new 3D scene of the game's 30 is first shown blended with the one before. */
    public static native void nativeSetInterpolate(boolean on);

    /** Widescreen mode: 0 off, 1 16:9, 2 21:9, 3 16:10. */
    public static native void nativeSetWide(int mode);

    /** The on-screen analog stick: x, y in -1..1 (y down), 0, 0 at rest. */
    public static native void nativeSetStick(float x, float y);

    /** The analog stick moves Link (on: the on-screen stick and a controller's left stick), or the D-pad does. */
    public static native void nativeSetStickMode(boolean on);

    /** The second display's surface (DualDisplay), or null when it goes: null returns once the game no longer
     *  draws into the old one. */
    public static native void nativeSetSecondWindow(android.view.Surface surface, int width, int height);

    /** Which screen the second display shows: SCREEN_TOUCH or SCREEN_TOP. */
    public static native void nativeSetSecondShows(int screen);

    /** A line for the program's log (log.txt): the displays found, for testers' bug reports. */
    public static native void nativeSecondLog(String line);

    /** A finger on the second display, in its surface's pixels: the stylus when it shows the touch screen. */
    public static native void nativeSecondTouch(float x, float y, boolean down);

    /** Continue: write the resume state (files/states/resume.state, .png, .txt) now, before quitting. */
    public static native void nativeRequestResume();

    /** The resume state asked for is written (or the game gave no moment for it). */
    public static native boolean nativeResumeDone();

    /** Tab-separated snapshot of all local achievements (header line + one line per achievement). */
    public static native String nativeAchievementsData();

    /** Reset all locally unlocked achievements. */
    public static native void nativeResetAchievements();
}
