package com.ntrrecomp.engine;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.io.IOException;

import static org.junit.Assert.*;

public class GameRegistryTest {
    @Rule
    public final TemporaryFolder tmp = new TemporaryFolder();

    private static GameConfig config(String id, String title) {
        return new GameConfig.Builder()
                .gameId(id)
                .shortTitle(title)
                .mainLibName(id.isEmpty() ? "main" : id + "_main")
                .build();
    }

    @Test
    public void standaloneUsesRootFilesDir() throws IOException {
        final File root = tmp.newFolder("files");
        final GameConfig ph = config("ph", "Phantom Hourglass");
        final GameRegistry reg = new GameRegistry(ph);

        assertFalse(reg.isSuite());
        assertEquals(ph, reg.defaultGame());
        assertEquals(ph, reg.byId("ph"));
        assertEquals(ph, reg.byId("missing"));
        assertEquals(root, GameRegistry.filesDir(root, reg.isSuite(), ph));
    }

    @Test
    public void suiteIsolatesPerGameFilesDir() throws IOException {
        final File root = tmp.newFolder("files");
        final GameConfig ph = config("ph", "Phantom Hourglass");
        final GameConfig st = config("st", "Spirit Tracks");
        final GameRegistry reg = new GameRegistry(ph, st);

        assertTrue(reg.isSuite());
        assertEquals(ph, reg.defaultGame());
        assertEquals(ph, reg.byId("ph"));
        assertEquals(st, reg.byId("st"));
        assertEquals(ph, reg.byId("unknown"));
        assertEquals(new File(root, "games/ph"), GameRegistry.filesDir(root, reg.isSuite(), ph));
        assertEquals(new File(root, "games/st"), GameRegistry.filesDir(root, reg.isSuite(), st));
    }
}
