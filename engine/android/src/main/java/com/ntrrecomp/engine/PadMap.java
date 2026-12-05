package com.ntrrecomp.engine;

import android.view.KeyEvent;

/**
 * The phone's side of the pad editor (frontend/src/button_map.cpp is the engine's): which controller button each of
 * the DS's 12 buttons is, kept in the app's settings as "pad_map" (the same text as settings.ini on PC) and handed to
 * the game with NativeInput.nativeSetPadMap. A rebind swaps with the DS button that had the new controller button, so
 * nothing is lost; L3, R3 and the Home / Mode button keep their own uses and are never bound.
 */
final class PadMap {
    static final String PREF = "pad_map";
    static final String[] DS_NAMES = {"A", "B", "X", "Y", "L", "R", "Start", "Select", "Up", "Down", "Left", "Right"};
    /** By position, as on a Nintendo pad (the DS's A is the right face button). */
    static final String[] NINTENDO = {"east", "south", "north", "west", "lb", "rb", "start", "back", "up", "down", "left", "right"};
    /** By label, as printed on an Xbox-style pad (the DS's A is the bottom face button): the game's default. */
    static final String[] XBOX = {"south", "east", "west", "north", "lb", "rb", "start", "back", "up", "down", "left", "right"};
    private static final String[] IDS = {"south", "east", "west", "north", "back", "start", "lb", "rb", "up", "down", "left", "right"};
    private static final String[] LABELS = {"Bottom face button", "Right face button", "Left face button", "Top face button",
            "Select / Back", "Start / Menu", "L / L1 / LB", "R / R1 / RB", "D-pad up", "D-pad down", "D-pad left",
            "D-pad right"};

    final String[] pad = XBOX.clone();

    static PadMap parse(String text) {
        final PadMap m = new PadMap();
        if (text == null) return m;
        final String[] items = text.split(",");
        for (int i = 0; i < items.length && i < DS_NAMES.length; i++)
            if (items[i].equals("none") || index(items[i]) >= 0) m.pad[i] = items[i];
        return m;
    }

    @Override
    public String toString() {
        return String.join(",", pad);
    }

    /** 0 Nintendo, 1 Xbox, 2 custom. */
    int layout() {
        if (java.util.Arrays.equals(pad, NINTENDO)) return 0;
        if (java.util.Arrays.equals(pad, XBOX)) return 1;
        return 2;
    }

    void bind(int ds, String id) {
        for (int i = 0; i < pad.length; i++)
            if (i != ds && pad[i].equals(id)) pad[i] = pad[ds];
        pad[ds] = id;
    }

    static String label(String id) {
        final int i = index(id);
        return i >= 0 ? LABELS[i] : "(none)";
    }

    private static int index(String id) {
        for (int i = 0; i < IDS.length; i++)
            if (IDS[i].equals(id)) return i;
        return -1;
    }

    /** The controller button a key event is (SDL's names, as the game reads it), or null for one that can't be bound. */
    static String fromKeyCode(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_BUTTON_A: return "south";
            case KeyEvent.KEYCODE_BUTTON_B: return "east";
            case KeyEvent.KEYCODE_BUTTON_X: return "west";
            case KeyEvent.KEYCODE_BUTTON_Y: return "north";
            case KeyEvent.KEYCODE_BUTTON_L1: return "lb";
            case KeyEvent.KEYCODE_BUTTON_R1: return "rb";
            case KeyEvent.KEYCODE_BUTTON_START: return "start";
            case KeyEvent.KEYCODE_BUTTON_SELECT: return "back";
            case KeyEvent.KEYCODE_DPAD_UP: return "up";
            case KeyEvent.KEYCODE_DPAD_DOWN: return "down";
            case KeyEvent.KEYCODE_DPAD_LEFT: return "left";
            case KeyEvent.KEYCODE_DPAD_RIGHT: return "right";
            default: return null;  // (L3, R3, Home / Mode, triggers: kept for their own uses)
        }
    }
}
