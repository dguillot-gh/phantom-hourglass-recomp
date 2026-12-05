package com.ntrrecomp.engine;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;

import static org.junit.Assert.*;

public class GameConfigTest {
    @Rule
    public final TemporaryFolder tmp = new TemporaryFolder();

    private static GameConfig.Builder baseBuilder() {
        return new GameConfig.Builder()
                .shortTitle("TestGame")
                .allReleasesLabel("USA or Europe")
                .romGroups(
                        new GameConfig.RomGroup("USA", new String[] {"aaa", "bbb"}),
                        new GameConfig.RomGroup("Europe Rev 0", new String[] {"ccc"}),
                        new GameConfig.RomGroup("Europe Rev 1", new String[] {"ddd", "eee"})
                );
    }

    @Test
    public void shellAcceptsAllGroupsEvenWhenBuiltShaIsEmpty() {
        final GameConfig cfg = baseBuilder().shell(true).builtRomSha1("").build();
        assertArrayEquals(new String[] {"aaa", "bbb", "ccc", "ddd", "eee"}, cfg.acceptedRomSha1s());
        assertTrue(cfg.isSupportedRom("aaa"));
        assertTrue(cfg.isSupportedRom("ccc"));
        assertTrue(cfg.isSupportedRom("eee"));
        assertFalse(cfg.isSupportedRom("zzz"));
        assertEquals("USA or Europe", cfg.activeReleaseLabel());
    }

    @Test
    public void nonShellRestrictsToBuiltGroup() {
        final GameConfig cfg = baseBuilder().shell(false).builtRomSha1("ddd").build();
        assertArrayEquals(new String[] {"ddd", "eee"}, cfg.acceptedRomSha1s());
        assertTrue(cfg.isSupportedRom("ddd"));
        assertTrue(cfg.isSupportedRom("eee"));
        assertFalse(cfg.isSupportedRom("aaa"));
        assertEquals("Europe Rev 1", cfg.activeReleaseLabel());
        assertTrue(cfg.unsupportedRomMessage("badsha").contains("Europe Rev 1"));
        assertTrue(cfg.unsupportedRomMessage("badsha").contains("badsha"));
    }

    @Test
    public void isEuropeRomChecksHeaderCode() throws IOException {
        final File files = tmp.newFolder("files");
        final File romDir = new File(files, "rom");
        romDir.mkdirs();
        final File rom = new File(romDir, "game.nds");
        assertFalse(LauncherLook.isEuropeRom(files, "rom/game.nds", "AZEP"));

        final byte[] hdr = new byte[16];
        System.arraycopy("AZEP".getBytes(StandardCharsets.US_ASCII), 0, hdr, 12, 4);
        try (FileOutputStream out = new FileOutputStream(rom)) {
            out.write(hdr);
        }
        assertTrue(LauncherLook.isEuropeRom(files, "rom/game.nds", "AZEP"));
        assertFalse(LauncherLook.isEuropeRom(files, "rom/game.nds", "BKIP"));
    }
}
