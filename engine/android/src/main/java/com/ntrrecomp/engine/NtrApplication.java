package com.ntrrecomp.engine;

import android.app.Application;

/** Base {@link Application} for Phantom Tracks Android apps: provides {@link GameConfig} to every process. */
public abstract class NtrApplication extends Application implements GameConfig.Provider {
    private volatile GameConfig config;

    protected abstract GameConfig createGameConfig();

    @Override
    public void onCreate() {
        super.onCreate();
        config = createGameConfig();
    }

    @Override
    public GameConfig gameConfig() {
        if (config == null) {
            synchronized (this) {
                if (config == null) config = createGameConfig();
            }
        }
        return config;
    }
}
