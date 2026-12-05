package com.phrecomp.ph;

import android.app.Activity;
import android.app.AlertDialog;
import android.view.KeyEvent;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;

/**
 * The game's menu (the pad's ≡ button): a scrolling panel over the right part of the screen, the game still
 * visible beside it. Tapping outside it or Back closes it. (Laid out like the PS1 recomp apps' menu.)
 *
 * Screen: touch screen, top screen or both. Display: sharp or smooth picture, FPS counter, Software or Compute
 * renderer and internal resolution. Save states: 12 slots with a picture of each, save and
 * load. Game: quit. Controls: each on-screen control on or off, opacity, size.
 */
final class PhMenu {
    private static final int ACCENT = 0xFF8AB4FF, PANEL = 0xF0181820, ROW = 0xFF2A2A34, HINT = 0xFF9090A0;

    private final GameActivity activity;
    private final DsPad pad;
    private final SharedPreferences prefs;
    private final float dp;
    private FrameLayout root;
    private ScrollView scroll;
    private LinearLayout list;  // the panel's contents (rebuilt by refresh)
    private int panelW;
    private static final int SLOTS = 12, COLUMNS = 3;

    PhMenu(GameActivity activity, DsPad pad, SharedPreferences prefs) {
        this.activity = activity;
        this.pad = pad;
        this.prefs = prefs;
        this.dp = activity.getResources().getDisplayMetrics().density;
    }

    boolean isOpen() { return root != null; }

    void close() {
        if (root == null) return;
        select(null);
        ((ViewGroup) root.getParent()).removeView(root);
        root = null;
    }

    void open() {
        if (root != null) return;
        final ViewGroup host = (ViewGroup) pad.getParent();
        if (host == null) return;
        pad.releaseAll();
        root = new FrameLayout(activity);
        root.setBackgroundColor(0x55000000);
        root.setOnClickListener(v -> close());  // a tap outside the panel

        scroll = new ScrollView(activity);
        scroll.setBackgroundColor(PANEL);
        scroll.setOnClickListener(v -> { });  // taps inside do not close it
        list = new LinearLayout(activity);
        list.setOrientation(LinearLayout.VERTICAL);
        list.setPadding(px(16), px(10), px(16), px(24));
        scroll.addView(list);
        final int screenW = activity.getResources().getDisplayMetrics().widthPixels;
        // 46%: wide enough for the five tab names on one line on a phone held sideways (they wrapped at 40%).
        panelW = Math.min(screenW, Math.max(px(340), (int) (screenW * 0.46f)));
        build(list);
        root.addView(scroll, new FrameLayout.LayoutParams(panelW, ViewGroup.LayoutParams.MATCH_PARENT, Gravity.END));
        host.addView(root, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
    }

    /** Rebuilds the panel's contents with the new values, in place (the panel stays, so it does not flash). */
    private void refresh() {
        if (root == null) return;
        final int y = scroll.getScrollY();
        list.removeAllViews();
        build(list);
        scroll.post(() -> scroll.scrollTo(0, y));
    }

    // ---- contents ---------------------------------------------------------------------------------------------------
    private static final String[] TABS = {"Display", "Graphics", "Controls", "States", "Game"};
    private int tab = 0;  // the part of the menu shown (TABS)

    private void build(LinearLayout list) {
        final LinearLayout head = new LinearLayout(activity);
        head.setGravity(Gravity.CENTER_VERTICAL);
        final TextView title = text("Menu", 22, Color.WHITE);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        head.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        final TextView fps = text(String.format(java.util.Locale.US, "%.1f fps", PhInput.nativeGameFps()), 13, HINT);
        fps.setPadding(0, 0, px(8), 0);
        head.addView(fps);
        final TextView x = text("✕", 24, Color.WHITE);
        x.setPadding(px(12), px(4), px(4), px(4));
        x.setOnClickListener(v -> close());
        head.addView(x);
        list.addView(head);

        // Tabs, one part of the menu at a time (it had grown into one long list).
        chips(list, TABS, tab, i -> {
            if (i == tab) return;
            tab = i;
            refresh();
            scroll.post(() -> scroll.scrollTo(0, 0));
        }, null);

        if (tab == 0) {
            section(list, "Screen");
            chips(list, new String[] {"Touch screen", "Top screen", "Both"}, pad.screen(), i -> {
                pad.setScreen(i);
                refresh();
            }, null);
            toggle(list, "Portrait", "Hold the phone upright: both screens stacked, like a DS held open, the controls "
                    + "under them (also the ⟳ button).", activity.portrait(), on -> {
                        close();
                        activity.setPortrait(on);
                    });

            section(list, "Display");
            list.addView(label("Picture", "Sharp keeps the DS's pixels crisp; smooth softens them when they are scaled up."));
            final boolean smooth = prefs.getBoolean("smooth", false);
            chips(list, new String[] {"Sharp", "Smooth"}, smooth ? 1 : 0, i -> {
                prefs.edit().putBoolean("smooth", i == 1).apply();
                PhInput.nativeSetSmooth(i == 1);
                refresh();
            }, null);
            toggle(list, "HD text", "Renders dialogue text with a smooth vector font at screen resolution.",
                    prefs.getBoolean("hd_text", false), on -> {
                        prefs.edit().putBoolean("hd_text", on).apply();
                        PhInput.nativeSetHdText(on);
                    });
            toggle(list, "Top text on touch", "With only the touch screen shown, dialogue written on the top screen "
                    + "appears as subtitles at the bottom of the touch screen.",
                    prefs.getBoolean("subtitles", false), on -> {
                        prefs.edit().putBoolean("subtitles", on).apply();
                        PhInput.nativeSetSubtitles(on);
                    });
            list.addView(label("Picture size", "Fit keeps the DS's shape; Stretch fills the whole screen (the controls sit "
                    + "over the picture)."));
            chips(list, new String[] {"Fit", "Stretch"}, prefs.getBoolean("stretch", false) ? 1 : 0, i -> {
                prefs.edit().putBoolean("stretch", i == 1).apply();
                PhInput.nativeSetStretch(i == 1);
                refresh();
            }, null);
            toggle(list, "FPS counter", "The game's frames per second. Drag it anywhere on the screen.",
                    prefs.getBoolean("fps", false), on -> {
                        prefs.edit().putBoolean("fps", on).apply();
                        activity.setFpsShown(on);
                    });

            // Dual-screen handhelds: one DS screen on each display (DualDisplay). Only with a second display.
            final DualDisplay dual = activity.dualDisplay();
            final String found = DualDisplay.found(activity);
            if (found != null) {
                section(list, "Second display");
                toggle(list, "Dual screen", "One DS screen on each display (found: " + found + "). Off leaves the "
                        + "second display to other apps.", DualDisplay.enabled(prefs), on -> {
                            prefs.edit().putBoolean(DualDisplay.PREF_ON, on).apply();
                            if (dual != null) dual.update();
                            refresh();
                        });
                if (DualDisplay.enabled(prefs)) {
                    list.addView(label("Second display shows", "AYN Thor: Touch screen (its lower screen is Android's "
                            + "second display; touching it works). Devices whose lower screen is the main one, or a TV: "
                            + "Top screen."));
                    chips(list, new String[] {"Touch screen", "Top screen"}, DualDisplay.shows(prefs), i -> {
                        prefs.edit().putInt(DualDisplay.PREF_SHOWS, i).apply();
                        if (dual != null) dual.update();
                        refresh();
                    }, null);
                }
            }
        } else if (tab == 1) {
            section(list, "Graphics");
            // Software, OpenGL (melonDS's OpenGL renderer: much faster on weak phones such as the LG V30, but its 3D can
            // flicker in some scenes) or Compute (accurate). If a driver's compute feature is missing, the runtime falls
            // back to OpenGL automatically; if graphics cannot start at all, it falls back to software.
            final boolean graphicsFailed = PhInput.nativeGpuFailed();
            final boolean computeFailed = !graphicsFailed && PhInput.nativeComputeFailed();
            final boolean hardware = prefs.getBoolean("gpu", true) && !graphicsFailed;
            final boolean software = !hardware;
            final boolean opengl = hardware && (computeFailed || !prefs.getBoolean("compute", true));
            final int scale = Math.min(4, prefs.getInt("scale", 2));
            list.addView(label("Renderer", graphicsFailed
                    ? "Hardware rendering could not start; the DS software renderer is active."
                    : computeFailed
                        ? "Compute is unavailable on this phone; the standard GPU renderer is drawing the game."
                        : "Compute draws the game at higher resolution with accurate 3D. OpenGL is much faster on older "
                            + "phones, but some 3D can flicker. Software uses the DS's native picture."));
            final int current = software ? 0 : opengl ? 1 : 2;
            chips(list, new String[] {"Software", "OpenGL", "Compute"}, current, i -> {
                if (i == current) return;
                final boolean useHardware = i > 0;
                final boolean useCompute = i == 2;
                final int newScale = Math.min(4, prefs.getInt("scale", 2));
                prefs.edit().putBoolean("gpu", useHardware).putBoolean("compute", useCompute)
                        .putInt("scale", newScale).apply();
                if (useHardware) {
                    // A GPU renderer made in a running game can fail on some drivers (LG V30, Adreno 540: "Output oFlags
                    // location ... exceeds max allowed" at link, 2026-11-03), and the game then falls back to software
                    // for the rest of the run. At launch it starts fine: continue from here in a fresh game.
                    close();
                    activity.restartWithResume();
                    return;
                }
                PhInput.nativeSetCompute(false);
                PhInput.nativeSetVideo(false, 1);
                PhInput.nativeSetWide(0);
                pad.setWide(0);
                refresh();
            }, new boolean[] {true, true, true});  // (each GPU choice restarts, so a failed start this run is no reason to grey it)
            list.addView(label("Internal resolution", hardware ? "Higher resolution; up to 4× on Android."
                    : "Software runs at the DS's native resolution."));
            // (Compute is capped at 4× on Android.)
            final int[] scales = {1, 2, 4};
            int chosen = 0;
            for (int i = 1; i < scales.length; i++) if (hardware && scales[i] == scale) chosen = i;
            chips(list, new String[] {"1×", "2×", "4×"}, chosen, i -> {
                if (i == 0) return;
                prefs.edit().putInt("scale", scales[i]).apply();
                PhInput.nativeSetVideo(true, scales[i]);
                refresh();
            }, new boolean[] {software, hardware, hardware});
            if (opengl) {
                list.addView(label("3D textures", (computeFailed ? "Compute is unavailable, so the standard GPU renderer is active. "
                        : "") + "Pixels keeps the DS's blocky texels; Smooth blends them; Sharp keeps them crisp with soft edges between; xBR redraws their edges as smooth lines, "
                        + "like an emulator's xBRZ (more work for the GPU)."));
                final int textures = Math.max(0, Math.min(3, prefs.getInt("textures", 0)));
                chips(list, new String[] {"Pixels", "Smooth", "Sharp", "xBR"}, textures, i -> {
                    prefs.edit().putInt("textures", i).apply();
                    PhInput.nativeSetTextures(i);
                    refresh();
                }, new boolean[] {true, true, true, true});
            }
            // The 3D at 60 fps (a test, off by default): the game draws its 3D at 30 fps; each new scene is first shown
            // blended with the one before. Each blended scene is built a second time, which weak phones feel (the
            // Moto G reaches about 47-56 fps in Phantom Hourglass with OpenGL or Compute even without it).
            toggle(list, "3D at 60 fps (test)", "Smoother 3D motion: the game's 30 fps 3D is blended up to 60. Adds one "
                    + "frame of delay and some work each frame; on phones that already drop below 60 fps it can slow "
                    + "the game down.", prefs.getBoolean("interpolate", false), on -> {
                        prefs.edit().putBoolean("interpolate", on).apply();
                        PhInput.nativeSetInterpolate(on);
                    });
            final boolean wideAvailable = prefs.getBoolean("gpu", true) && !PhInput.nativeGpuFailed();
            final int wideMode = prefs.getBoolean("wide", false) ? Math.max(1, Math.min(3, prefs.getInt("wide_mode", 1))) : 0;
            final int[] wideModes = {0, 3, 1, 2};  // the chips: 4:3 (off), 16:10, 16:9, 21:9
            int wideChosen = 0;
            for (int i = 0; i < wideModes.length; i++) if (wideModes[i] == wideMode) wideChosen = i;
            list.addView(label("Widescreen", "With OpenGL or Compute, shows more of the world at the sides. Some objects may appear late at the edges."));
            chips(list, new String[] {"4:3", "16:10", "16:9", "21:9"}, wideChosen, i -> {
                final int mode = wideAvailable ? wideModes[i] : 0;
                if (mode == wideMode) return;
                prefs.edit().putBoolean("wide", mode != 0).putInt("wide_mode", mode == 0 ? 1 : mode).apply();
                if (wideAvailable) {  // a new width makes a new GPU renderer: same as a renderer change (above)
                    close();
                    activity.restartWithResume();
                    return;
                }
                PhInput.nativeSetWide(mode);
                pad.setWide(mode);
                refresh();
            }, new boolean[] {true, wideAvailable, wideAvailable, wideAvailable});
        } else if (tab == 2) {
            section(list, "Controls");
            toggle(list, "Analog stick", "In place of the D-pad, like the 3DS's circle pad: Link walks the way you push it, "
                    + "running at the rim. A controller's left stick does the same.", pad.stickMode(), pad::setStickMode);
            row(list, "Move and resize controls", () -> {
                close();
                pad.startEditing();
            });
            for (String[] g : DsPad.GROUPS) {
                final String id = g[0];
                toggle(list, g[1], null, pad.groupOn(id), on -> pad.setGroup(id, on));
            }
            row(list, "Opacity: " + pad.opacityPercent() + "%", () -> {
                pad.cycleOpacity();
                refresh();
            });
            row(list, "Size: " + pad.sizeName(), () -> {
                pad.cycleSize();
                refresh();
            });
            padEditor(list);
        } else if (tab == 3) {
            states(list);
        } else {
            section(list, "Game");
            list.addView(label("Language", "Takes effect next time you start from the title screen (not Continue)."));
            final boolean eur = LauncherLook.isEuropeRom(activity.getFilesDir());
            final String[] langValues = eur ? new String[] {"auto", "en", "fr", "de", "it", "es"}
                                            : new String[] {"auto", "en", "fr", "es"};
            final String[] langChips = eur ? new String[] {"Auto", "EN", "FR", "DE", "IT", "ES"}
                                           : new String[] {"Auto", "EN", "FR", "ES"};
            final String langNow = prefs.getString("language", "auto");
            int langChosen = 0;
            for (int i = 0; i < langValues.length; i++) if (langValues[i].equals(langNow)) langChosen = i;
            chips(list, langChips, langChosen, i -> {
                prefs.edit().putString("language", langValues[i]).apply();
                refresh();
            }, null);
            final File achFile = new File(activity.getFilesDir(), "saves/achievements.txt");
            row(list, "Achievements (" + PhAchievementsUi.summaryText(achFile, true) + ")", () ->
                    PhAchievementsUi.showDialog(activity, achFile, true, this::refresh));
            row(list, "Report a bug", () -> BugReport.share(activity));
            row(list, "Quit the game", () -> {
                close();
                activity.onBackPressed();
            });

            section(list, "Developer (testing only)");
            list.addView(label("For testing only", "These options help measure and test the game. Gameplay bugs may "
                    + "happen while they are on, and they are not saved: the next start is back to normal."));
            toggle(list, "Unpaced", "No 60 fps limit: the game runs as fast as this device can, without sound. The FPS "
                    + "counter shows how much headroom there is.", PhInput.unpacedOn, on -> {
                PhInput.unpacedOn = on;
                PhInput.nativeSetUnpaced(on);
            });
            if (prefs.getBoolean(LauncherLook.PREF_DEV, false)) devRows(list);
        }

        final TextView about = text("The game's own code runs natively (recompiled for this phone); melonDS provides "
                + "the DS hardware. Touch the picture: it is the stylus.", 12, HINT);
        about.setPadding(0, px(20), 0, 0);
        list.addView(about);
    }

    // ---- developer mode (the launcher's Developer options): the PC menu's Dev rows ----------------------------------
    private void devRows(LinearLayout list) {
        section(list, "Dev (developer mode)");
        list.addView(label("Developer mode is on", "Testing only: jumping, warping and the debug state can put the game "
                + "in a state it never reaches normally. Turn it off in the launcher's Settings, Developer options."));
        row(list, "Jump to a test state…", () -> {
            final String[] states = PhInput.nativeDevTestStates();
            if (states.length == 0) {
                dialog().setMessage("No test states: put .state files in the app's files/teststates/ (a .txt of the "
                        + "same name beside one gives its label).").setPositiveButton("OK", null).show();
                return;
            }
            dialog().setTitle("Jump to").setItems(states, (d, w) -> {
                PhInput.nativeDevLoadTestState(w);
                close();
            }).setNegativeButton("Cancel", null).show();
        });
        final String armed = PhInput.nativeDevWarpText();
        if (armed.isEmpty()) {
            row(list, "Warp to…", this::warpDialog);
        } else {
            list.addView(label("Warp", armed));
            row(list, "Cancel the warp", () -> {
                PhInput.nativeDevWarpCancel();
                refresh();
            });
        }
        toggle(list, "Debug overlay", "Live info top left: course and map, FPS, frame times, the renderer.",
                PhInput.devOverlay, on -> {
                    PhInput.devOverlay = on;
                    PhInput.nativeDevSetOverlay(on);
                });
        list.addView(label("Game speed", null));
        chips(list, new String[] {"1×", "2×", "4×", "Unpaced"}, PhInput.devSpeed, i -> {
            PhInput.devSpeed = i;
            PhInput.nativeDevSetSpeed(i);
            refresh();
        }, null);
        toggle(list, "Pause the game", "Holds the game (as F10 on PC); Step one frame advances it.", PhInput.devHold,
                on -> {
                    PhInput.devHold = on;
                    PhInput.nativeDevSetHold(on);
                });
        row(list, "Step one frame (paused)", PhInput::nativeDevStep);
        row(list, "Debug save", () -> PhInput.nativeDevDebugState(false));
        row(list, "Debug load", () -> {
            PhInput.nativeDevDebugState(true);
            close();
        });
    }

    private android.app.AlertDialog.Builder dialog() {
        return new android.app.AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert);
    }

    /** Warp to: a course, then its map and entrance (0-255, as on PC); armed, the next exit Link takes leads there. */
    private void warpDialog() {
        final String[] courses = PhInput.nativeDevWarpCourses();
        dialog().setTitle("Warp to").setSingleChoiceItems(courses, Math.min(PhInput.devCourse, courses.length - 1),
                (d, course) -> {
                    d.dismiss();
                    PhInput.devCourse = course;
                    final LinearLayout box = new LinearLayout(activity);
                    box.setGravity(Gravity.CENTER);
                    final android.widget.NumberPicker map = picker(PhInput.devMap), entrance = picker(PhInput.devEntrance);
                    box.addView(labelled("Map", map));
                    box.addView(labelled("Entrance", entrance));
                    dialog().setTitle(courses[course]).setView(box).setPositiveButton("Arm", (x, w) -> {
                        PhInput.devMap = map.getValue();
                        PhInput.devEntrance = entrance.getValue();
                        PhInput.nativeDevWarpArm(course, PhInput.devMap, PhInput.devEntrance);
                        close();  // (back to the game: take any exit)
                    }).setNegativeButton("Cancel", null).show();
                }).setNegativeButton("Cancel", null).show();
    }

    private android.widget.NumberPicker picker(int value) {
        final android.widget.NumberPicker p = new android.widget.NumberPicker(activity);
        p.setMinValue(0);
        p.setMaxValue(255);
        p.setValue(Math.max(0, Math.min(255, value)));
        return p;
    }

    private LinearLayout labelled(String name, View v) {
        final LinearLayout col = new LinearLayout(activity);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setGravity(Gravity.CENTER_HORIZONTAL);
        col.setPadding(px(16), px(8), px(16), 0);
        col.addView(text(name, 14, Color.WHITE));
        col.addView(v);
        return col;
    }

    // ---- save states ------------------------------------------------------------------------------------------------
    private File slotFile(int slot, String ext) {
        return new File(new File(activity.getFilesDir(), "states"), String.format(java.util.Locale.US, "slot-%02d.%s", slot, ext));
    }

    /** When the slot was saved, or null if it is empty. */
    private String slotTime(int slot) {
        if (!slotFile(slot, "state").isFile()) return null;
        try (BufferedReader r = new BufferedReader(new FileReader(slotFile(slot, "txt")))) {
            final String line = r.readLine();
            return line != null && !line.isEmpty() ? line : "saved";
        } catch (java.io.IOException e) {
            return "saved";
        }
    }

    /** The slot's picture: the screen the player is looking at (the file has both, top then bottom). */
    private Bitmap slotPicture(int slot) {
        final Bitmap both = BitmapFactory.decodeFile(slotFile(slot, "png").getAbsolutePath());
        if (both == null || both.getWidth() != 256 || both.getHeight() != 384) return null;
        return Bitmap.createBitmap(both, 0, pad.screen() == PhInput.SCREEN_TOP ? 0 : 192, 256, 192);
    }

    /** A grid of the 12 slots (tap one to choose it), then Save and Load for the chosen one. */
    private void states(LinearLayout list) {
        section(list, "Save states");
        final int chosen = Math.max(1, Math.min(SLOTS, prefs.getInt("slot", 1)));
        final int cardW = (panelW - px(32) - px(6) * (COLUMNS - 1)) / COLUMNS;
        LinearLayout line = null;
        for (int i = 1; i <= SLOTS; i++) {
            if ((i - 1) % COLUMNS == 0) {
                line = new LinearLayout(activity);
                list.addView(line);
            }
            final int slot = i;
            final String when = slotTime(slot);
            final boolean sel = slot == chosen;
            final LinearLayout card = new LinearLayout(activity);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setPadding(px(3), px(3), px(3), px(3));
            card.setBackground(rounded(sel ? ACCENT : 0xFF202028));
            final ImageView pic = new ImageView(activity);
            pic.setScaleType(ImageView.ScaleType.FIT_XY);
            pic.setBackgroundColor(when == null ? 0xFF121218 : ROW);
            final Bitmap b = when != null ? slotPicture(slot) : null;
            if (b != null) pic.setImageBitmap(b);
            card.addView(pic, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, (cardW - px(6)) * 3 / 4));
            final TextView name = text(slot + (when == null ? "  empty" : "  " + when), 11,
                    sel ? Color.BLACK : when == null ? 0xFF707078 : Color.WHITE);
            name.setSingleLine(true);
            name.setPadding(px(2), px(2), 0, 0);
            card.addView(name);
            card.setOnClickListener(v -> {
                prefs.edit().putInt("slot", slot).apply();
                refresh();
            });
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(cardW, ViewGroup.LayoutParams.WRAP_CONTENT);
            lp.setMargins((i - 1) % COLUMNS == 0 ? 0 : px(6), px(6), 0, 0);
            line.addView(card, lp);
        }
        final boolean used = slotTime(chosen) != null;
        chips(list, new String[] {"Save to " + chosen, "Load " + chosen}, -1, i -> {
            if (i == 0) PhInput.nativeSaveState(chosen);
            else PhInput.nativeLoadState(chosen);
            close();  // (back to the game: "Saved to slot N" shows over it)
        }, new boolean[] {true, used});
        final TextView h = text("A state is the whole game at that moment. Loading one never changes your save in "
                + "the game itself.", 12, HINT);
        h.setPadding(px(4), px(4), 0, 0);
        list.addView(h);
    }

    // ---- widgets ----------------------------------------------------------------------------------------------------
    interface OnToggle { void set(boolean on); }

    interface OnChoice { void pick(int index); }

    private int px(float v) { return (int) (v * dp + 0.5f); }

    private TextView text(String s, float sp, int color) {
        final TextView t = new TextView(activity);
        t.setText(s);
        t.setTextColor(color);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        return t;
    }

    private GradientDrawable rounded(int color) {
        final GradientDrawable bg = new GradientDrawable();
        bg.setColor(color);
        bg.setCornerRadius(px(10));
        return bg;
    }

    /**
     * The pad editor: a controller's buttons, as a preset (Nintendo: by position; Xbox: by label) or one DS button at
     * a time (tap it, then press the controller button it becomes). The same map as the PC's Buttons menu.
     */
    private void padEditor(LinearLayout list) {
        final PadMap map = PadMap.parse(prefs.getString(PadMap.PREF, null));
        section(list, "Controller buttons");
        toggle(list, "Button actions", "A talks, picks up and attacks what is in front of Link; B swings the sword, "
                + "Y + B spins, A + a direction rolls, the D-pad runs (Y + D-pad walks), Select + D-pad opens the menus. "
                + "Works with a controller and the on-screen buttons. (A ROM with a D-pad patch keeps its own.)",
                prefs.getBoolean("pad_play", true), on -> {
                    prefs.edit().putBoolean("pad_play", on).apply();
                    PhInput.nativeSetPadPlay(on);
                });
        list.addView(label("Controls", "Auto: a controller in use brings the pointer for menus and hides the on-screen "
                + "buttons; a touch brings them back. Controller: always (Select + Start opens this menu). Touch: never."));
        chips(list, new String[] {"Auto", "Controller", "Touch"}, prefs.getInt("pad_mode", 0), i -> {
            prefs.edit().putInt("pad_mode", i).apply();
            PhInput.nativeSetPadMode(i);
            pad.setMode(i);
            refresh();
        }, null);
        list.addView(label("Layout", "Nintendo: the right face button is the DS's A (by position). Xbox: the button "
                + "labeled A is the DS's A. Or tap a button below to change it."));
        chips(list, new String[] {"Nintendo", "Xbox", "Custom"}, map.layout(), i -> {
            if (i == 2) return;
            System.arraycopy(i == 0 ? PadMap.NINTENDO : PadMap.XBOX, 0, map.pad, 0, map.pad.length);
            savePadMap(map);
        }, new boolean[] {true, true, false});
        for (int i = 0; i < PadMap.DS_NAMES.length; i++) {
            final int ds = i;
            row(list, PadMap.DS_NAMES[i] + ":  " + PadMap.label(map.pad[i]), () -> capturePad(map, ds));
        }
    }

    private void savePadMap(PadMap map) {
        prefs.edit().putString(PadMap.PREF, map.toString()).apply();
        PhInput.nativeSetPadMap(map.toString());
        refresh();
    }

    /** Waits for the controller button the DS button becomes; Cancel (or the screen's Back) leaves it as it was. */
    private void capturePad(PadMap map, int ds) {
        final AlertDialog dialog = new AlertDialog.Builder(activity, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle("DS " + PadMap.DS_NAMES[ds])
                .setMessage("Press the controller button for the DS's " + PadMap.DS_NAMES[ds] + ".\n\n"
                        + "A button another DS button had swaps places with this one. L3, R3 and Home keep their own uses.")
                .setNegativeButton("Cancel", null)
                .create();
        dialog.setOnKeyListener((d, keyCode, event) -> {
            if (keyCode == KeyEvent.KEYCODE_BACK && !event.isFromSource(android.view.InputDevice.SOURCE_GAMEPAD)) return false;
            if (event.getAction() != KeyEvent.ACTION_DOWN || event.getRepeatCount() > 0) return true;
            final String id = PadMap.fromKeyCode(keyCode);
            if (id == null) return true;  // (not one that can be bound: keep waiting)
            map.bind(ds, id);
            d.dismiss();
            savePadMap(map);
            return true;
        });
        dialog.show();
    }

    private void section(LinearLayout list, String name) {
        final TextView t = text(name.toUpperCase(java.util.Locale.US), 13, ACCENT);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(0, px(18), 0, px(4));
        list.addView(t);
    }

    private void row(LinearLayout list, String name, Runnable action) {
        final TextView t = text(name, 17, Color.WHITE);
        t.setPadding(px(12), 0, px(12), 0);
        t.setGravity(Gravity.CENTER_VERTICAL);
        t.setBackground(rounded(ROW));
        t.setOnClickListener(v -> action.run());
        final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, px(48));
        lp.topMargin = px(6);
        list.addView(t, lp);
    }

    private LinearLayout label(String name, String hint) {
        final LinearLayout box = new LinearLayout(activity);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setPadding(0, px(10), 0, 0);
        box.addView(text(name, 17, Color.WHITE));
        if (hint != null) box.addView(text(hint, 12, HINT));
        return box;
    }

    private void toggle(LinearLayout list, String name, String hint, boolean on, OnToggle onToggle) {
        final LinearLayout row = new LinearLayout(activity);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.addView(label(name, hint), new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        final Switch sw = new Switch(activity);
        // (The app's theme is the old pre-Holo one, whose switch is a faint ON / OFF label: a track and knob of our own.)
        final android.content.res.ColorStateList trackColors = new android.content.res.ColorStateList(
                new int[][] {{android.R.attr.state_checked}, {}}, new int[] {ACCENT, 0xFF44444F});
        final GradientDrawable track = new GradientDrawable();
        track.setCornerRadius(px(13));
        track.setSize(px(46), px(26));
        track.setColor(trackColors);
        final GradientDrawable thumb = new GradientDrawable();
        thumb.setShape(GradientDrawable.OVAL);
        thumb.setSize(px(26), px(26));
        thumb.setColor(Color.WHITE);
        thumb.setStroke(px(3), trackColors);
        sw.setTrackDrawable(track);
        sw.setThumbDrawable(thumb);
        sw.setShowText(false);
        sw.setText(null);
        sw.setChecked(on);
        sw.setOnCheckedChangeListener((b, checked) -> onToggle.set(checked));
        row.addView(sw);
        row.setOnClickListener(v -> sw.toggle());
        list.addView(row);
    }

    // ---- a controller (as on PC: the D-pad or stick moves between the choices, A chooses, B closes) ----

    private View selected;  // the choice the controller is on (a light frame), null: none yet

    /** A controller's key while the menu is open: always the menu's (true). */
    boolean onControllerKey(KeyEvent e) {
        if (root == null) return false;
        final boolean down = e.getAction() == KeyEvent.ACTION_DOWN;
        switch (e.getKeyCode()) {
            case KeyEvent.KEYCODE_DPAD_UP: case KeyEvent.KEYCODE_DPAD_LEFT:
                if (down) step(-1);
                return true;
            case KeyEvent.KEYCODE_DPAD_DOWN: case KeyEvent.KEYCODE_DPAD_RIGHT:
                if (down) step(+1);
                return true;
            case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_DPAD_CENTER: case KeyEvent.KEYCODE_ENTER:
                if (!down && e.getRepeatCount() == 0) choose();
                return true;
            case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BACK:
                if (!down) close();
                return true;
            default:
                return true;
        }
    }

    /** The stick or the D-pad's hat while the menu is open (-1 up / previous, +1 down / next). */
    void onControllerMove(int direction) {
        if (root != null && direction != 0) step(direction);
    }

    private void choose() {
        if (selected != null && selected.isAttachedToWindow()) selected.performClick();
        else step(+1);
    }

    /** The choices in the panel, top to bottom (a clickable row counts once, not the switch inside it). */
    private void choices(View v, java.util.List<View> out) {
        if (v.getVisibility() != View.VISIBLE) return;
        if (v != list && v.isClickable() && v.isEnabled()) {
            out.add(v);
            return;
        }
        if (v instanceof ViewGroup) {
            final ViewGroup g = (ViewGroup) v;
            for (int i = 0; i < g.getChildCount(); i++) choices(g.getChildAt(i), out);
        }
    }

    private void step(int by) {
        if (list == null) return;
        final java.util.List<View> all = new java.util.ArrayList<>();
        choices(list, all);
        if (all.isEmpty()) return;
        int i = selected == null ? -1 : all.indexOf(selected);
        i = i < 0 ? (by > 0 ? 0 : all.size() - 1) : Math.max(0, Math.min(all.size() - 1, i + by));
        select(all.get(i));
    }

    private void select(View v) {
        if (selected != null) selected.setForeground(null);
        selected = v;
        if (v == null) return;
        final GradientDrawable frame = new GradientDrawable();
        frame.setCornerRadius(px(8));
        frame.setStroke(px(3), Color.WHITE);  // (white: it shows on a chosen, accent-coloured choice too)
        v.setForeground(frame);
        // (into view: the panel scrolls)
        final android.graphics.Rect r = new android.graphics.Rect();
        v.getDrawingRect(r);
        scroll.offsetDescendantRectToMyCoords(v, r);
        final int top = scroll.getScrollY(), h = scroll.getHeight(), margin = px(24);
        if (r.top - margin < top) scroll.smoothScrollTo(0, Math.max(0, r.top - margin));
        else if (r.bottom + margin > top + h) scroll.smoothScrollTo(0, r.bottom + margin - h);
    }

    /** A row of choices; `enabled` (may be null: all) greys out the ones not available. */
    private void chips(LinearLayout list, String[] names, int selected, OnChoice onChoice, boolean[] enabled) {
        final LinearLayout row = new LinearLayout(activity);
        for (int i = 0; i < names.length; i++) {
            final int index = i;
            final boolean on = enabled == null || enabled[i];
            final boolean sel = i == selected;
            final TextView b = text(names[i], 16, sel ? Color.BLACK : on ? Color.WHITE : 0xFF606068);
            b.setGravity(Gravity.CENTER);
            b.setTypeface(Typeface.DEFAULT_BOLD);
            // One line always ("Graphics" wrapped to "Graphic / s"): the text shrinks a little instead when a name
            // doesn't fit (a narrow screen).
            b.setMaxLines(1);
            b.setAutoSizeTextTypeUniformWithConfiguration(11, 16, 1, TypedValue.COMPLEX_UNIT_SP);
            b.setBackground(rounded(sel ? ACCENT : on ? ROW : 0xFF202028));
            if (on) b.setOnClickListener(v -> onChoice.pick(index));
            final LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, px(44), 1);
            lp.setMargins(i == 0 ? 0 : px(6), px(6), 0, px(4));
            row.addView(b, lp);
        }
        list.addView(row);
    }
}
