package com.ntrrecomp.engine;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

import static org.junit.Assert.*;

public class SuiteImporterTest {
    @Rule
    public final TemporaryFolder tmp = new TemporaryFolder();

    private static void writeBytes(File f, byte[] data) throws IOException {
        f.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write(data);
        }
    }

    private static byte[] readBytes(File f) throws IOException {
        try (FileInputStream in = new FileInputStream(f)) {
            final ByteArrayOutputStream bos = new ByteArrayOutputStream();
            final byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) bos.write(buf, 0, n);
            return bos.toByteArray();
        }
    }

    @Test
    public void exportAndImportBundleRoundTripIsByteIdenticalAndExcludesRom() throws IOException {
        final File srcFiles = tmp.newFolder("src_files");
        final byte[] savData = new byte[] {0x01, 0x02, 0x03, 0x55, (byte) 0xAA};
        final byte[] stateData = "NTRS_STATE_PAYLOAD".getBytes(StandardCharsets.UTF_8);
        final byte[] prefsData = "<map><boolean name=\"gpu\" value=\"true\" /></map>".getBytes(StandardCharsets.UTF_8);

        writeBytes(new File(srcFiles, "saves/azee.sav"), savData);
        writeBytes(new File(srcFiles, "states/slot-01.state"), stateData);
        writeBytes(new File(srcFiles, "rom/azee.nds"), "SHOULD_NOT_EXPORT".getBytes(StandardCharsets.UTF_8));
        final File srcPrefs = new File(tmp.getRoot(), "ph_pad.xml");
        writeBytes(srcPrefs, prefsData);

        final ByteArrayOutputStream zipOut = new ByteArrayOutputStream();
        final int exported = SuiteImporter.exportBundle(srcFiles, srcPrefs, zipOut);
        assertEquals(3, exported);

        final File dstFiles = tmp.newFolder("dst_files");
        final File dstPrefs = new File(tmp.getRoot(), "dst_prefs/ph_pad.xml");
        final SuiteImporter.ImportResult res = SuiteImporter.importBundle(
                new ByteArrayInputStream(zipOut.toByteArray()), dstFiles, dstPrefs);

        assertTrue(res.ok);
        assertEquals(3, res.filesCopied);
        assertFalse(res.romCopied);
        assertTrue(SuiteImporter.isImported(dstFiles));
        assertArrayEquals(savData, readBytes(new File(dstFiles, "saves/azee.sav")));
        assertArrayEquals(stateData, readBytes(new File(dstFiles, "states/slot-01.state")));
        assertArrayEquals(prefsData, readBytes(dstPrefs));
        assertFalse(new File(dstFiles, "rom/azee.nds").exists());
        // Source files remain untouched.
        assertTrue(new File(srcFiles, "saves/azee.sav").isFile());
    }
}
