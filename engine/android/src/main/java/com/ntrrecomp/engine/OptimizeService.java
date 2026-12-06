package com.ntrrecomp.engine;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;

import java.io.File;

/**
 * The game build with clang (shell APK with the phone clang inside, GameOptimizer.available), as a foreground service
 * with a progress notification, so it carries on when the player leaves the app: recompile the ROM to C, compile it
 * with clang -O2, link. When clang fails, TinyCC builds the game instead (a working, slower game). The launcher shows
 * the same progress in its dialog.
 */
public class OptimizeService extends Service {
    private static final String CHANNEL = "optimise";
    private static final int ID = 7;
    static final String EXTRA_GAME_ID = "game_id";
    private static volatile boolean running;
    static volatile String activeGameId = "";
    /** The last result: null while none, "" when done with clang, else what happened (TinyCC fallback or error). */
    static volatile String result;
    /** How long the last build took (ms), for the launcher's message. */
    static volatile long millis;
    /** What it is doing, for the dialog and the notification. */
    static volatile String stage = "";

    static void start(Context c) { start(c, GameConfig.of(c)); }

    static void start(Context c, GameConfig cfg) {
        if (running) return;
        running = true;  // (set here so the launcher's dialog sees it at once)
        activeGameId = cfg.gameId;
        result = null;
        stage = "Recompiling your ROM\u2026";
        final Intent i = new Intent(c, OptimizeService.class).putExtra(EXTRA_GAME_ID, cfg.gameId);
        if (Build.VERSION.SDK_INT >= 26) c.startForegroundService(i);
        else c.startService(i);
    }

    static boolean running() { return running; }

    /** 0-100 over the whole build. */
    static int progress() {
        final int p = GameOptimizer.progress;
        return stage.startsWith("Compiling") ? 5 + Math.max(0, p) * 95 / 100 : 2;
    }

    @Override
    public IBinder onBind(Intent intent) { return null; }

    private Notification note(GameConfig cfg, String text, boolean ongoing, int progress) {
        final Notification.Builder b = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(this, CHANNEL)
                : new Notification.Builder(this);
        b.setSmallIcon(android.R.drawable.stat_sys_download).setContentTitle(cfg.shortTitle).setContentText(text)
                .setOngoing(ongoing).setOnlyAlertOnce(true);
        if (progress >= 0) b.setProgress(100, progress, false);
        return b.build();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        final String gid = intent != null ? intent.getStringExtra(EXTRA_GAME_ID) : activeGameId;
        final GameConfig cfg = GameRegistry.of(this).byId(gid);
        activeGameId = cfg.gameId;
        final NotificationManager nm = (NotificationManager) getSystemService(NOTIFICATION_SERVICE);
        if (Build.VERSION.SDK_INT >= 26)
            nm.createNotificationChannel(new NotificationChannel(CHANNEL, "Game build", NotificationManager.IMPORTANCE_LOW));
        final Notification first = note(cfg, "Building the game\u2026", true, 0);
        if (Build.VERSION.SDK_INT >= 29) startForeground(ID, first, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        else startForeground(ID, first);
        if (intent == null) {  // (restarted by Android after a kill: nothing in flight)
            running = false;
            stopSelf();
            return START_NOT_STICKY;
        }
        running = true;
        final Handler ui = new Handler(Looper.getMainLooper());
        final Runnable tick = new Runnable() {
            @Override
            public void run() {
                if (!running) return;
                nm.notify(ID, note(cfg, stage + " " + progress() + "%", true, progress()));
                ui.postDelayed(this, 2000);
            }
        };
        ui.postDelayed(tick, 2000);
        new Thread(() -> {
            final long t0 = System.currentTimeMillis();
            final File files = GameRegistry.filesDir(this, cfg);
            final File rom = new File(files, cfg.romRelPath);
            final File module = new File(files, "game/" + cfg.moduleLibName);
            //noinspection ResultOfMethodCallIgnored
            module.getParentFile().mkdirs();
            String outcome;
            String error = GameBuilder.run(this, cfg, rom, module, false);
            final long recompiled = System.currentTimeMillis();
            BugReport.buildLog(this, cfg, "recompile " + (error == null ? "done" : "failed: " + error) + " in " + (recompiled - t0) + " ms");
            if (error == null) {
                stage = "Compiling the game with clang\u2026";
                error = GameOptimizer.run(this, cfg, module);
            }
            if (error == null) {
                outcome = "";
            } else {
                BugReport.buildLog(this, cfg, "clang build failed, TinyCC instead: " + error);
                stage = "Compiling the game (quick compiler)\u2026";
                final String tcc = GameBuilder.run(this, cfg, rom, module, true);
                outcome = tcc == null ? "Built with the quick compiler (clang failed: " + error + ")"
                        : "The game could not be built: " + tcc;
            }
            GameBuilder.deleteTree(GameOptimizer.dir(this, cfg));
            if (module.isFile() && (outcome.isEmpty() || outcome.startsWith("Built"))) GameBuilder.stamp(this, cfg);
            millis = System.currentTimeMillis() - t0;
            BugReport.buildLog(this, cfg, "game build finished in " + millis + " ms: " + (outcome.isEmpty() ? "clang" : outcome));
            final String done = outcome;
            ui.post(() -> {
                result = done;
                running = false;
                stopForeground(true);
                nm.notify(ID, note(cfg, done.isEmpty() ? "The game is ready (built in " + (millis / 1000) + " s)."
                        : done, false, -1));
                stopSelf();
            });
        }).start();
        return START_NOT_STICKY;
    }
}
