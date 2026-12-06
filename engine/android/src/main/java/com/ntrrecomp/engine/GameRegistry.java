package com.ntrrecomp.engine;

import android.content.Context;

import java.io.File;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;

/**
 * Registry of games built into this Android app: 1 game for standalone PH/ST apps, or multiple games (PH + ST)
 * for the Phantom Tracks universal suite. Also resolves per-game data directories so each game's ROM, module,
 * saves, and states stay isolated.
 */
public final class GameRegistry {
    public interface Provider {
        GameRegistry gameRegistry();
    }

    private final List<GameConfig> games;

    public GameRegistry(GameConfig... configs) {
        this.games = Collections.unmodifiableList(Arrays.asList(configs));
    }

    public GameRegistry(List<GameConfig> configs) {
        this.games = Collections.unmodifiableList(new java.util.ArrayList<>(configs));
    }

    public static GameRegistry of(Context c) {
        final Context app = c.getApplicationContext();
        if (app instanceof Provider) return ((Provider) app).gameRegistry();
        if (app instanceof GameConfig.Provider) return new GameRegistry(((GameConfig.Provider) app).gameConfig());
        throw new IllegalStateException("Application must implement GameRegistry.Provider: " + app);
    }

    public List<GameConfig> games() {
        return games;
    }

    public boolean isSuite() {
        return games.size() > 1;
    }

    public GameConfig defaultGame() {
        if (games.isEmpty()) throw new IllegalStateException("GameRegistry is empty");
        return games.get(0);
    }

    public GameConfig byId(String id) {
        if (id != null && !id.isEmpty()) {
            for (GameConfig g : games) {
                if (id.equals(g.gameId)) return g;
            }
        }
        return defaultGame();
    }

    /**
     * Per-game data directory: standalone apps (1 game) use root {@code files/} for 100% backwards compatibility;
     * the universal suite (>1 games) isolates each game under {@code files/games/<gameId>/}.
     */
    public static File filesDir(Context c, GameConfig cfg) {
        final File root = c.getFilesDir();
        final GameRegistry reg = of(c);
        return filesDir(root, reg.isSuite(), cfg);
    }

    /** Pure helper for unit testing without an Android Context. */
    static File filesDir(File rootFilesDir, boolean suite, GameConfig cfg) {
        if (!suite || cfg == null || cfg.gameId.isEmpty()) return rootFilesDir;
        return new File(rootFilesDir, "games/" + cfg.gameId);
    }
}
