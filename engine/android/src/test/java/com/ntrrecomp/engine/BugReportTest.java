package com.ntrrecomp.engine;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

import static org.junit.Assert.*;

public class BugReportTest {
    @Rule
    public final TemporaryFolder tmp = new TemporaryFolder();

    @Test
    public void textHelpers() throws IOException {
        assertEquals("fallback", BugReport.firstLine("   \nsecond", "fallback"));
        assertEquals("first", BugReport.firstLine("first\r\nsecond", "fallback"));
        assertEquals("[...]\ncde\nfgh", BugReport.tailLines("abc\ncde\nfgh", 8));
        assertEquals("short", BugReport.tailLines("short", 10));

        final File f = tmp.newFile("log.txt");
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write("0123456789".getBytes(StandardCharsets.UTF_8));
        }
        assertEquals("[...]\n6789", BugReport.tail(f, 4));
        assertEquals("", BugReport.tail(new File(tmp.getRoot(), "missing.txt"), 4));
    }

    @Test
    public void romLineFormatsHeaderAndSha1() throws IOException {
        assertEquals("none yet", BugReport.romLine(new File(tmp.getRoot(), "missing.nds")));
        final File rom = tmp.newFile("test.nds");
        final byte[] hdr = new byte[16];
        System.arraycopy("BKIP".getBytes(StandardCharsets.US_ASCII), 0, hdr, 12, 4);
        try (FileOutputStream out = new FileOutputStream(rom)) {
            out.write(hdr);
        }
        final String line = BugReport.romLine(rom);
        assertTrue(line.startsWith("BKIP (Europe), 0 MB, SHA-1 "));
        assertEquals("BKIP (Europe), 0 MB, SHA-1 ".length() + 40, line.length());
    }
}
