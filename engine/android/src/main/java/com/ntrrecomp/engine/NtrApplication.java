package com.ntrrecomp.engine;

import android.app.Application;

/** Base {@link Application} for Phantom Tracks Android apps: provides {@link GameRegistry} and {@link GameConfig}. */
public abstract class NtrApplication extends Application implements GameConfig.Provider, GameRegistry.Provider {
    private volatile GameRegistry registry;

    protected abstract GameConfig createGameConfig();

    /** Override in multi-game suite builds to register all included games. */
    protected GameRegistry createGameRegistry() {
        return new GameRegistry(createGameConfig());
    }

    @Override
    public void onCreate() {
        super.onCreate();
        registry = createGameRegistry();
    }

    @Override
    public GameRegistry gameRegistry() {
        if (registry == null) {
            synchronized (this) {
                if (registry == null) registry = createGameRegistry();
            }
        }
        return registry;
    }

    @Override
    public GameConfig gameConfig() {
        return gameRegistry().defaultGame();
    }
}
