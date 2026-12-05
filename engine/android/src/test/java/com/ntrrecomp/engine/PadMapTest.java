package com.ntrrecomp.engine;

import android.view.KeyEvent;

import org.junit.Test;

import static org.junit.Assert.*;

public class PadMapTest {
    @Test
    public void defaultLayoutIsXbox() {
        final PadMap m = new PadMap();
        assertEquals(1, m.layout());
        assertEquals("south,east,west,north,lb,rb,start,back,up,down,left,right", m.toString());
    }

    @Test
    public void parseRecognizesNintendoXboxAndCustom() {
        final PadMap n = PadMap.parse(String.join(",", PadMap.NINTENDO));
        assertEquals(0, n.layout());

        final PadMap custom = PadMap.parse("west,none,east");
        assertEquals(2, custom.layout());
        assertEquals("west", custom.pad[0]);
        assertEquals("none", custom.pad[1]);
        assertEquals("east", custom.pad[2]);

        // Invalid tokens are ignored, leaving defaults intact.
        final PadMap bad = PadMap.parse("invalid_btn,south");
        assertEquals("south", bad.pad[0]);
        assertEquals("south", bad.pad[1]);
    }

    @Test
    public void bindSwapsWithPreviousOwner() {
        final PadMap m = new PadMap();
        assertEquals("south", m.pad[0]); // A
        assertEquals("east", m.pad[1]);  // B
        m.bind(0, "east");
        assertEquals("east", m.pad[0]);
        assertEquals("south", m.pad[1]);
    }

    @Test
    public void labelsAndKeyCodes() {
        assertEquals("Bottom face button", PadMap.label("south"));
        assertEquals("(none)", PadMap.label("none"));
        assertEquals("(none)", PadMap.label("unknown"));
        assertEquals("south", PadMap.fromKeyCode(KeyEvent.KEYCODE_BUTTON_A));
        assertEquals("rb", PadMap.fromKeyCode(KeyEvent.KEYCODE_BUTTON_R1));
        assertNull(PadMap.fromKeyCode(KeyEvent.KEYCODE_BUTTON_THUMBL));
    }
}
