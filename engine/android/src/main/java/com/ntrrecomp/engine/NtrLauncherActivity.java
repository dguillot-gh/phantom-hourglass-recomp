package com.ntrrecomp.engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.View;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.MessageDigest;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * The start screen: bring in your own DS ROM (and, if you like, a save from another emulator), then play. The ROM
 * and the save are copied into the app's own storage; the originals are only read. A save is never overwritten without
 * a dated backup next to it.
 */
public class NtrLauncherActivity extends Activity {
    private static final int PICK_ROM = 1, PICK_SAVE = 2, EXPORT_SAVE = 3, PICK_MODULE = 4, PICK_OLD_ROM = 5,
            EXPORT_SUITE_BUNDLE = 6, IMPORT_SUITE_BUNDLE = 7;

    private static final String MODULE_HELP = "The game is compiled from your ROM on this phone once, so nothing from "
            + "the game is downloaded. It takes a few minutes, once.";

    private static final String SUITE_PREFS = "suite_prefs", PREF_SELECTED_GAME = "selected_game";

    private GameRegistry registry;
    private GameConfig cfg;
    private LauncherLook look;
    private boolean building;

    private File gameFiles() { return GameRegistry.filesDir(this, cfg); }

    private File rom() { return new File(gameFiles(), cfg.romRelPath); }

    /** The recompiled game, for a shell APK (cfg.shell): frontend main.cpp loads it from here when present. */
    private File module() { return new File(gameFiles(), "game/" + cfg.moduleLibName); }

    /** Which app install the game module was built by (lastUpdateTime:versionCode); a newer app rebuilds it. */
    private File moduleStamp() { return new File(gameFiles(), "game/built-for.txt"); }

    private String appStamp() { return GameBuilder.appStamp(this); }

    /** True when the app was updated since the game was built (the new engine needs the game built again). A module
     *  without a stamp (copied in by the PC scripts, or built before stamps) is taken as current. */
    private boolean moduleStale() {
        if (!cfg.shell || !module().isFile() || !moduleStamp().isFile()) return false;
        try (BufferedReader r = new BufferedReader(new FileReader(moduleStamp()))) {
            final String line = r.readLine();
            return line == null || !line.trim().equals(appStamp());
        } catch (IOException e) {
            return false;
        }
    }

    private File save() { return new File(gameFiles(), cfg.saveRelPath); }

    /** The resume state the game writes when it quits or goes to the background (frontend main.cpp). */
    private File resume(String ext) { return new File(gameFiles(), "states/resume." + ext); }

    /** Intent extra from the game (NtrGameActivity.restartWithResume): continue it again at once, in a fresh process. */
    static final String EXTRA_RELAUNCH = "relaunch";

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
    }

    /** Continue, once the old game process has exited (SDL's native side starts once per process), or after 4 s. */
    private void relaunchWhenGameGone(long until) {
        boolean alive = false;
        final android.app.ActivityManager am = (android.app.ActivityManager) getSystemService(ACTIVITY_SERVICE);
        final java.util.List<android.app.ActivityManager.RunningAppProcessInfo> procs = am.getRunningAppProcesses();
        if (procs != null)
            for (android.app.ActivityManager.RunningAppProcessInfo p : procs)
                if (p.processName.equals(getPackageName() + ":game")) alive = true;
        if (alive && System.currentTimeMillis() < until) {
            getWindow().getDecorView().postDelayed(() -> relaunchWhenGameGone(until), 100);
            return;
        }
        startActivity(new Intent(this, cfg.gameActivityClass)
                .putExtra(NtrGameActivity.EXTRA_GAME_ID, cfg.gameId)
                .putExtra(NtrGameActivity.EXTRA_CONTINUE, true));
    }

    private void launchGame(Intent intent) {
        intent.putExtra(NtrGameActivity.EXTRA_GAME_ID, cfg.gameId);
        startActivity(intent);
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        registry = GameRegistry.of(this);
        final String savedId = getSharedPreferences(SUITE_PREFS, MODE_PRIVATE).getString(PREF_SELECTED_GAME, "");
        cfg = registry.byId(savedId);
        look = new LauncherLook(this, cfg);
        setContentView(look.root);
        refresh();
    }

    private void selectGame(GameConfig next) {
        if (next == cfg) return;
        cfg = next;
        getSharedPreferences(SUITE_PREFS, MODE_PRIVATE).edit().putString(PREF_SELECTED_GAME, cfg.gameId).apply();
        look.setGameConfig(cfg);
        refresh();
    }

    @Override
    protected void onResume() {
        super.onResume();
        look.hideSystemBars();
        refresh();
        UpdateCheck.maybeCheck(this, cfg, prefs(), this::refresh);
        if (cfg.shell && !building && OptimizeService.running()) {
            if (!registry.isSuite() || cfg.gameId.equals(OptimizeService.activeGameId)) buildGame(false);
        }
        // (a migration's build of another ROM, left when its game ended without quitting: not needed any more)
        if (!building && !migrationReady) GameBuilder.deleteTree(Migrate.module(gameFiles(), cfg).getParentFile());
        // Benchmark from adb (the game activity is not exported): am start -n <pkg>/<LauncherActivity>
        //   --ei bench_frames 1320 [--ez bench_continue true]  ->  the game unpaced, quits after N frames, log "bench:".
        if (getIntent() != null && getIntent().getIntExtra("bench_frames", 0) > 0) {
            final int n = getIntent().getIntExtra("bench_frames", 0);
            final boolean cont = getIntent().getBooleanExtra("bench_continue", false);
            getIntent().removeExtra("bench_frames");
            // (--ez bench_paced true: at the DS's 60 fps like normal play, to see whether it holds and at what CPU cost)
            final boolean paced = getIntent().getBooleanExtra("bench_paced", false);
            launchGame(new Intent(this, cfg.gameActivityClass).putExtra("unpaced", !paced).putExtra("exit_after", n)
                    .putExtra(NtrGameActivity.EXTRA_CONTINUE, cont));
        }
        if (getIntent() != null && getIntent().getBooleanExtra(EXTRA_RELAUNCH, false)) {
            getIntent().removeExtra(EXTRA_RELAUNCH);
            if (resume("state").isFile()) relaunchWhenGameGone(System.currentTimeMillis() + 4000);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) look.hideSystemBars();
    }

    @Override
    public boolean dispatchKeyEvent(android.view.KeyEvent e) {
        return look.onKey(e) || super.dispatchKeyEvent(e);
    }

    private SharedPreferences prefs() { return getSharedPreferences(cfg.prefsName, MODE_PRIVATE); }

    /** Builds the start screen (LauncherLook: the KH Birth by Sleep port's style). */
    private void refresh() {
        final LinearLayout column = look.begin(cfg.title, cfg.subtitle,
                cfg.backgroundFactory != null ? cfg.backgroundFactory.create(this) : null);
        if (registry.isSuite()) {
            final LinearLayout switcher = look.row(column);
            for (GameConfig g : registry.games()) {
                final File gf = GameRegistry.filesDir(this, g);
                final boolean hasRom = new File(gf, g.romRelPath).isFile();
                final boolean hasMod = !g.shell || new File(gf, "game/" + g.moduleLibName).isFile();
                final String badge = hasRom && hasMod ? " \u00b7 Ready" : hasRom ? " \u00b7 Build" : "";
                final View tab = look.small(switcher, (g == cfg ? "\u25b8 " : "") + g.shortTitle + badge, () -> selectGame(g));
                tab.setAlpha(g == cfg ? 1.0f : 0.72f);
            }
        }
        if (!rom().isFile()) {
            column.addView(look.text("First-time setup", 20, Color.WHITE, true));
            final TextView info = look.text(cfg.romHelpText(), 15, 0xFFDDDDDD, false);
            info.setPadding(0, look.dp(8), 0, look.dp(20));
            column.addView(info);
            look.button(column, "Choose game ROM (.nds)\u2026", null, () -> pick(PICK_ROM)).requestFocus();
            if (registry.isSuite() && !SuiteImporter.isImported(gameFiles())) {
                look.button(column, "Move from standalone app",
                        "Copy saves, save states, and settings from your existing " + cfg.shortTitle + " app",
                        this::moveFromStandalone);
            }
            return;
        }
        if (cfg.shell && !module().isFile()) {
            column.addView(look.text("One more step: build the game", 20, Color.WHITE, true));
            final TextView info = look.text(MODULE_HELP, 15, 0xFFDDDDDD, false);
            info.setPadding(0, look.dp(8), 0, look.dp(20));
            column.addView(info);
            look.button(column, "Build the game", null, () -> buildGame(false)).requestFocus();
            look.button(column, "Use a game module built on a PC\u2026", cfg.moduleLibName, () -> pick(PICK_MODULE));
            return;
        }
        if (moduleStale() && !building) {
            // The app was updated: build the game again for the new version first (the ROM is kept; saves stay).
            column.post(() -> buildGame(true));
        }
        final View first;
        if (resume("state").isFile()) {
            first = look.button(column, "Continue", "Where you last quit \u00b7 " + resumeTime(), () ->
                    launchGame(new Intent(this, cfg.gameActivityClass).putExtra(NtrGameActivity.EXTRA_CONTINUE, true)));
            look.button(column, "Start game", "From the title screen (in-game saves)",
                    () -> launchGame(new Intent(this, cfg.gameActivityClass)));
        } else {
            first = look.button(column, "Start game", "From the title screen",
                    () -> launchGame(new Intent(this, cfg.gameActivityClass)));
        }
        final int foreign = Migrate.foreign(gameFiles(), rom()).size();
        if (foreign > 0)
            look.button(column, "Migrate save states", foreign + (foreign == 1 ? " state" : " states")
                    + " made with another ROM: open one with it, then save in the game", this::migrate);
        final String update = UpdateCheck.available(cfg, prefs());
        if (update != null)
            look.button(column, "Update to " + update, "A new version is out: download it from GitHub (saves stay)",
                    () -> UpdateCheck.install(this, cfg, prefs()));
        final LinearLayout row = look.row(column);
        look.small(row, "Save file", this::saveFile);
        look.small(row, "Trophies", () -> {
            if (cfg.achievementsHandler != null) {
                final File achFile = new File(gameFiles(), "saves/achievements.txt");
                cfg.achievementsHandler.show(this, achFile, false, this::refresh);
            }
        });
        look.small(row, "Settings", () -> look.settings(prefs(), cfg.gpuDefault, this::refresh));
        look.small(row, "Game ROM", this::gameRom);
        final LinearLayout row2 = look.row(column);
        look.small(row2, "Report a bug", () -> BugReport.share(this, cfg));
        if (registry.isSuite()) {
            if (!SuiteImporter.isImported(gameFiles())) look.small(row2, "Move saves", this::moveFromStandalone);
            look.small(row2, "Uninstall", this::uninstallGame);
        } else {
            look.small(row2, "Move to suite", this::exportSuiteBundle);
        }
        look.note(column, LauncherLook.summary(prefs(), cfg.gpuDefault) + "  \u00b7  Save states: in the game's \u2261 menu");
        first.requestFocus();
    }

    private void saveFile() {
        final String when = save().isFile() ? "Last saved: " + new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US)
                .format(new Date(save().lastModified())) : "No save yet (the game makes one when you save in it).";
        look.dialog().setTitle("Save file").setMessage(when + "\n\nImport a save from melonDS (.sav): the save "
                        + "already here is kept as a dated backup. Export copies the save out.")
                .setPositiveButton("Import\u2026", (d, w) -> pick(PICK_SAVE))
                .setNeutralButton("Export\u2026", (d, w) -> {
                    final Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType("application/octet-stream");
                    i.putExtra(Intent.EXTRA_TITLE, cfg.exportSaveName);
                    startActivityForResult(i, EXPORT_SAVE);
                })
                .setNegativeButton("Back", null).show();
    }

    private void gameRom() {
        final AlertDialog.Builder b = look.dialog().setTitle("Game ROM").setMessage("Ready: " + rom().getName() + " ("
                        + (rom().length() >> 20) + " MB)\n\nChoose the ROM again to replace it. Saves and save "
                        + "states stay." + (cfg.shell ? "\n\nGame module: " + (module().isFile()
                        ? (module().length() >> 20) + " MB, " + new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US)
                        .format(new Date(module().lastModified())) : "none") + "." + optimisedText() : ""))
                .setPositiveButton("Choose ROM\u2026", (d, w) -> pick(PICK_ROM))
                .setNegativeButton("Back", null);
        if (cfg.shell) b.setNeutralButton("Rebuild game", (d, w) -> buildGame(false));
        b.show();
    }

    /** How the game was built, for the Game ROM dialog (GameOptimizer writes game/optimised.txt). */
    private String optimisedText() {
        if (!GameOptimizer.available(this)) return "";
        if (OptimizeService.running() && (!registry.isSuite() || cfg.gameId.equals(OptimizeService.activeGameId)))
            return "\n\nBuilding: " + OptimizeService.progress() + "%";
        final File done = new File(gameFiles(), "game/optimised.txt");
        if (done.isFile()) {
            try (BufferedReader r = new BufferedReader(new FileReader(done))) {
                return "\n\nBuilt with " + r.readLine();
            } catch (IOException ignored) {
                // (fall through)
            }
        }
        return module().isFile() ? "\n\nBuilt with the quick compiler (TinyCC)." : "";
    }

    /** When the resume state was written ("MM-DD HH:MM", from resume.txt). */
    private String resumeTime() {
        try (BufferedReader r = new BufferedReader(new FileReader(resume("txt")))) {
            final String line = r.readLine();
            if (line != null && !line.isEmpty()) return line.trim();
        } catch (IOException ignored) {
            // (no time: the file's date instead)
        }
        return new SimpleDateFormat("MM-dd HH:mm", Locale.US).format(new Date(resume("state").lastModified()));
    }

    private void pick(int request) {
        final Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        startActivityForResult(i, request);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        final Uri uri = data.getData();
        if (request == LauncherLook.REQUEST_BACKGROUND) {
            final String error = look.importBackground(uri);
            refresh();
            if (error != null) look.dialog().setMessage(error).setPositiveButton("OK", null).show();
            return;
        }
        // Large copies off the UI thread.
        new Thread(() -> {
            String message;
            try {
                if (request == PICK_OLD_ROM) message = importOldRom(uri);
                else if (request == PICK_ROM) message = importRom(uri);
                else if (request == PICK_MODULE) message = importModule(uri);
                else if (request == PICK_SAVE) message = importSave(uri);
                else if (request == EXPORT_SUITE_BUNDLE) {
                    try (OutputStream out = getContentResolver().openOutputStream(uri)) {
                        if (out == null) throw new IOException("cannot write bundle");
                        final int n = SuiteImporter.exportBundle(gameFiles(), prefsXmlFile(), out);
                        message = "Exported " + n + " files for Phantom Tracks (ROM excluded).";
                    }
                } else if (request == IMPORT_SUITE_BUNDLE) {
                    try (InputStream in = getContentResolver().openInputStream(uri)) {
                        if (in == null) throw new IOException("cannot open bundle");
                        final SuiteImporter.ImportResult res = SuiteImporter.importBundle(in, gameFiles(), prefsXmlFile());
                        message = res.message;
                    }
                } else message = exportSave(uri);
            } catch (IOException e) {
                message = "That did not work: " + e.getMessage();
            }
            if (request == PICK_OLD_ROM && message == null) {  // (that ROM: build it, then open the slot)
                final Migrate.Foreign f = migrating;
                runOnUiThread(() -> migrateSlot(f));
                return;
            }
            final String m = message;
            final boolean build = cfg.shell && request == PICK_ROM && m.startsWith("Game ROM ready");
            runOnUiThread(() -> {
                refresh();
                if (build) buildGame(false);  // (a new ROM needs its own game)
                else new AlertDialog.Builder(this).setMessage(m).setPositiveButton("OK", null).show();
            });
        }).start();
    }

    /**
     * Shell APK: builds files/game/<moduleLibName> from the ROM on the phone, with a progress bar. With the phone
     * clang in the APK (GameOptimizer.available), OptimizeService builds it with clang (a notification shows the
     * progress too, and the build carries on outside the app; TinyCC is its fallback); else TinyCC here (GameBuilder).
     */
    private void buildGame(boolean afterUpdate) {
        if (building) return;
        building = true;
        final boolean clang = GameOptimizer.available(this);
        final LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        final int pad = (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, 20, getResources().getDisplayMetrics());
        box.setPadding(pad, pad / 2, pad, 0);
        final TextView text = new TextView(this);
        text.setText("Recompiling your ROM\u2026");
        final android.widget.ProgressBar bar = new android.widget.ProgressBar(this, null,
                android.R.attr.progressBarStyleHorizontal);
        bar.setMax(100);
        final TextView note = new TextView(this);
        note.setText(clang ? "Built once on this phone with clang, for the best speed: several minutes on most "
                + "phones. You can leave the app: the notification shows the progress." : "");
        note.setAlpha(0.7f);
        box.addView(text);
        box.addView(bar);
        box.addView(note);
        final AlertDialog dialog = new AlertDialog.Builder(this)
                .setTitle(afterUpdate ? "App updated: building the game again" : "Building the game")
                .setView(box).setCancelable(false).show();
        final long start = System.currentTimeMillis();
        final boolean attach = clang && OptimizeService.running();  // (back in the app during a build: show it)
        if (!attach) {
            //noinspection ResultOfMethodCallIgnored
            module().delete();
            //noinspection ResultOfMethodCallIgnored
            new File(gameFiles(), "game/optimised.txt").delete();
        }
        if (clang && !attach) {
            if (Build.VERSION.SDK_INT >= 33) requestPermissions(new String[] {"android.permission.POST_NOTIFICATIONS"}, 3);
            OptimizeService.start(this, cfg);
        }
        final Runnable tick = new Runnable() {
            @Override
            public void run() {
                if (!dialog.isShowing()) return;
                if (clang && !OptimizeService.running()) {
                    finishBuild(dialog, OptimizeService.result == null || OptimizeService.result.isEmpty() ? null
                            : OptimizeService.result, OptimizeService.millis);
                    return;
                }
                final int p = clang ? OptimizeService.progress() : GameBuilder.progressSafe();
                final long secs = (System.currentTimeMillis() - start) / 1000;
                text.setText((clang ? OptimizeService.stage : p < 20 ? "Recompiling your ROM\u2026" : "Compiling the game\u2026")
                        + " " + p + "%   (" + secs / 60 + ":" + String.format(Locale.US, "%02d", secs % 60) + ")");
                bar.setProgress(p);
                getWindow().getDecorView().postDelayed(this, 300);
            }
        };
        tick.run();
        if (clang) return;
        new Thread(() -> {
            final String error = GameBuilder.run(this, cfg, rom(), module(), true);
            if (error == null) GameBuilder.stamp(this, cfg);
            final long ms = System.currentTimeMillis() - start;
            BugReport.buildLog(this, cfg, "TinyCC build " + (error == null ? "done" : "failed: " + error) + " in " + ms + " ms");
            runOnUiThread(() -> finishBuild(dialog, error, ms));
        }).start();
    }

    private File prefsXmlFile() {
        return new File(getApplicationInfo().dataDir + "/shared_prefs", cfg.prefsName + ".xml");
    }

    private void exportSuiteBundle() {
        final Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("application/zip");
        i.putExtra(Intent.EXTRA_TITLE, cfg.gameId.isEmpty() ? "phantom-tracks-saves.zip" : cfg.gameId + "-saves.zip");
        startActivityForResult(i, EXPORT_SUITE_BUNDLE);
    }

    private void moveFromStandalone() {
        final String authority = SuiteImporter.findLegacyAuthority(this, cfg.gameId);
        if (authority != null) {
            new Thread(() -> {
                final SuiteImporter.ImportResult res = SuiteImporter.importFromProvider(
                        this, authority, gameFiles(), prefsXmlFile());
                runOnUiThread(() -> {
                    refresh();
                    if (res.ok) {
                        look.dialog().setTitle("Migration complete").setMessage(res.message)
                                .setPositiveButton("OK", null).show();
                    } else if (res.keyMismatch) {
                        promptImportBundle("Your standalone " + cfg.shortTitle
                                + " app uses a different signing key. In the standalone app, tap \"Move to suite\" "
                                + "to save a .zip bundle, then import it here.");
                    } else {
                        look.dialog().setTitle("Migration").setMessage(res.message)
                                .setPositiveButton("OK", null).show();
                    }
                });
            }).start();
            return;
        }
        promptImportBundle("No standalone " + cfg.shortTitle + " app was detected on this device. "
                + "If you exported a save bundle (.zip) from it, you can import it here.");
    }

    private void promptImportBundle(String message) {
        look.dialog().setTitle("Move from standalone app")
                .setMessage(message)
                .setPositiveButton("Import .zip bundle\u2026", (d, w) -> {
                    final Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType("*/*");
                    startActivityForResult(i, IMPORT_SUITE_BUNDLE);
                })
                .setNegativeButton("Cancel", null).show();
    }

    private void uninstallGame() {
        final android.widget.CheckBox deleteSaves = new android.widget.CheckBox(this);
        deleteSaves.setText("Also delete saves and save states");
        deleteSaves.setChecked(false);
        final int pad = look.dp(16);
        deleteSaves.setPadding(pad, pad / 2, pad, 0);
        look.dialog().setTitle("Uninstall " + cfg.shortTitle)
                .setMessage("Removes the ROM and built game module for " + cfg.shortTitle
                        + ". Saves and save states are kept unless checked below.")
                .setView(deleteSaves)
                .setPositiveButton("Uninstall", (d, w) -> {
                    final File gf = gameFiles();
                    GameBuilder.deleteTree(new File(gf, "rom"));
                    GameBuilder.deleteTree(new File(gf, "game"));
                    GameBuilder.deleteTree(new File(gf, "opt"));
                    GameBuilder.deleteTree(new File(gf, "migrate"));
                    if (deleteSaves.isChecked()) {
                        GameBuilder.deleteTree(new File(gf, "saves"));
                        GameBuilder.deleteTree(new File(gf, "states"));
                    }
                    refresh();
                })
                .setNegativeButton("Cancel", null).show();
    }

    // ---- Migrate (Migrate.java): a save state made with another ROM of the game ----

    private Migrate.Foreign migrating;  // the slot being migrated while the player selects its ROM
    private boolean migrationReady;     // its build is done and "Open slot" is asked (onResume keeps the build)

    private void migrate() {
        final java.util.List<Migrate.Foreign> states = Migrate.foreign(gameFiles(), rom());
        if (states.isEmpty()) return;
        final String[] items = new String[states.size()];
        for (int i = 0; i < items.length; i++) items[i] = "Slot " + states.get(i).slot + " (" + states.get(i).when + ")";
        look.dialog().setTitle("Migrate a save state")
                .setItems(items, (d, which) -> migrateSlot(states.get(which)))
                .setNegativeButton("Back", null).show();
    }

    private void migrateSlot(Migrate.Foreign f) {
        final File old = Migrate.romFor(gameFiles(), f.id, rom());
        if (old != null) {
            buildMigration(f, old);
            return;
        }
        migrating = f;
        look.dialog().setTitle("Slot " + f.slot)
                .setMessage("Select the ROM slot " + f.slot + " was made with (for example " + cfg.migrateRomExample
                        + "). A copy is kept for next time.")
                .setPositiveButton("Select ROM\u2026", (d, w) -> pick(PICK_OLD_ROM))
                .setNegativeButton("Back", null).show();
    }

    /** The ROM a migrating state was made with: kept in rom/previous/ when it is that one. Null when done. */
    private String importOldRom(Uri uri) throws IOException {
        final Migrate.Foreign f = migrating;
        if (f == null) return "Pick the save state again.";
        final File dir = Migrate.previousDir(gameFiles()), tmp = new File(dir, "picked.tmp");
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        final String sha1 = copy(uri, tmp);
        if (Migrate.romId(tmp) != f.id) {
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
            return "That is not the ROM slot " + f.slot + " was made with.";
        }
        if (!tmp.renameTo(new File(dir, sha1 + ".nds"))) throw new IOException("cannot keep that ROM");
        return null;
    }

    /** Builds `old` beside the game (files/migrate/, the quick build), then opens the slot with it. */
    private void buildMigration(Migrate.Foreign f, File old) {
        if (!Migrate.gameCode(old).equals(Migrate.gameCode(rom()))) {
            look.dialog().setMessage("Slot " + f.slot + " is from another region (" + Migrate.gameCode(old) + ", your ROM is "
                    + Migrate.gameCode(rom()) + "): its save would not be yours.").setPositiveButton("OK", null).show();
            return;
        }
        if (building) return;
        building = true;
        final android.widget.ProgressBar bar = new android.widget.ProgressBar(this, null,
                android.R.attr.progressBarStyleHorizontal);
        bar.setMax(100);
        final TextView text = new TextView(this);
        final LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        final int pad = look.dp(20);
        box.setPadding(pad, pad / 2, pad, 0);
        box.addView(text);
        box.addView(bar);
        final AlertDialog dialog = new AlertDialog.Builder(this).setTitle("Building that ROM for slot " + f.slot)
                .setView(box).setCancelable(false).show();
        final long start = System.currentTimeMillis();
        final Runnable tick = new Runnable() {
            @Override
            public void run() {
                if (!dialog.isShowing()) return;
                final int p = GameBuilder.progressSafe();
                final long secs = (System.currentTimeMillis() - start) / 1000;
                text.setText((p < 20 ? "Recompiling\u2026" : "Compiling (the quick build)\u2026") + " " + p + "%   (" + secs / 60
                        + ":" + String.format(Locale.US, "%02d", secs % 60) + ")");
                bar.setProgress(p);
                getWindow().getDecorView().postDelayed(this, 300);
            }
        };
        tick.run();
        new Thread(() -> {
            final File module = Migrate.module(gameFiles(), cfg);
            GameBuilder.deleteTree(module.getParentFile());
            //noinspection ResultOfMethodCallIgnored
            module.getParentFile().mkdirs();
            final String error = GameBuilder.run(this, cfg, old, module, true);
            runOnUiThread(() -> {
                building = false;
                dialog.dismiss();
                if (error != null) {
                    look.dialog().setMessage(error).setPositiveButton("OK", null).show();
                    return;
                }
                // Continue's state carries the save it was made with: set aside, so it can't bring that save back.
                final String aside = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
                for (String ext : new String[] {"state", "png", "txt", "hdtext"}) {
                    final File r = resume(ext);
                    //noinspection ResultOfMethodCallIgnored
                    if (r.isFile()) r.renameTo(new File(r.getPath() + ".bak-" + aside));
                }
                migrationReady = true;
                look.dialog().setTitle("Slot " + f.slot)
                        .setOnDismissListener(d -> migrationReady = false)
                        .setMessage("The game now opens at slot " + f.slot + " with that ROM (a quick build: it may run "
                                + "slower). Save in the game (Menu, Save), then quit. Your save file then has that "
                                + "progress, for your current ROM: load it with Start game.")
                        .setPositiveButton("Open slot " + f.slot, (d, w) -> launchGame(
                                new Intent(this, cfg.gameActivityClass).putExtra(NtrGameActivity.EXTRA_MIGRATE_SLOT, f.slot)
                                        .putExtra(NtrGameActivity.EXTRA_MIGRATE_ROM, old.getAbsolutePath())))
                        .setNegativeButton("Back", null).show();
                refresh();
            });
        }).start();
    }

    private void finishBuild(AlertDialog dialog, String error, long ms) {
        building = false;
        dialog.dismiss();
        refresh();
        new AlertDialog.Builder(this).setMessage(error == null
                        ? "The game is ready (built in " + (ms / 1000) + " s). Press Start game."
                        : error.startsWith("Built") ? error + "\n\nThe game is ready. Press Start game." : error)
                .setPositiveButton("OK", null)
                .setNeutralButton(error != null && !error.startsWith("Built") ? "Report a bug" : null,
                        (d, w) -> BugReport.share(this, cfg))
                .show();
    }

    /** A shell APK's game: an arm64 ELF shared library. Which ROM it was built from is checked when the game starts. */
    private String importModule(Uri uri) throws IOException {
        final File dest = module(), tmp = new File(dest.getPath() + ".tmp");
        //noinspection ResultOfMethodCallIgnored
        dest.getParentFile().mkdirs();
        copy(uri, tmp);
        final byte[] h = new byte[20];
        try (InputStream in = new FileInputStream(tmp)) {
            if (in.read(h) != h.length) h[0] = 0;
        }
        // ELF magic, 64-bit (EI_CLASS 2), little-endian, shared object (e_type 3), AArch64 (e_machine 183).
        if (!(h[0] == 0x7f && h[1] == 'E' && h[2] == 'L' && h[3] == 'F' && h[4] == 2 && h[5] == 1 && h[16] == 3
                && (h[18] & 0xff) == 183 && h[19] == 0)) {
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
            return "That file is not a game module: choose the " + cfg.moduleLibName + " the PC build made for Android (arm64).";
        }
        if (dest.exists() && !dest.delete()) throw new IOException("cannot replace the game module");
        if (!tmp.renameTo(dest)) throw new IOException("cannot store the game module");
        GameBuilder.stamp(this, cfg);
        return "Game module ready (" + (dest.length() >> 20) + " MB). Press Start game.";
    }

    private String importRom(Uri uri) throws IOException {
        final File dest = rom(), tmp = new File(dest.getPath() + ".tmp");
        //noinspection ResultOfMethodCallIgnored
        dest.getParentFile().mkdirs();
        final String sha1 = copy(uri, tmp);
        if (cfg.isSupportedRom(sha1)) {
            if (dest.isFile()) Migrate.keepPrevious(gameFiles(), dest, sha1);  // (for Migrate)
            if (dest.exists() && !dest.delete()) throw new IOException("cannot replace the ROM");
            if (!tmp.renameTo(dest)) throw new IOException("cannot store the ROM");
            return "Game ROM ready. Press Play.";
        }
        //noinspection ResultOfMethodCallIgnored
        tmp.delete();
        return cfg.unsupportedRomMessage(sha1);
    }

    private String importSave(Uri uri) throws IOException {
        final File dest = save(), tmp = new File(dest.getPath() + ".tmp");
        //noinspection ResultOfMethodCallIgnored
        dest.getParentFile().mkdirs();
        copy(uri, tmp);
        if (tmp.length() != cfg.saveSize) {
            final long n = tmp.length();
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
            return "That save is " + n + " bytes; a " + cfg.shortTitle + " save is " + cfg.saveSize + " bytes (melonDS's .sav).";
        }
        if (dest.isFile()) {
            final String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
            if (!dest.renameTo(new File(dest.getPath() + ".bak-" + stamp))) throw new IOException("cannot back up the old save");
        }
        if (!tmp.renameTo(dest)) throw new IOException("cannot store the save");
        // Continue's state carries the save it was made with: set it aside, or it would bring the old save back.
        final String aside = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
        for (String ext : new String[] {"state", "png", "txt", "hdtext"}) {
            final File f = resume(ext);
            //noinspection ResultOfMethodCallIgnored
            if (f.isFile()) f.renameTo(new File(f.getPath() + ".bak-" + aside));
        }
        return "Save imported (the previous one, if any, is kept as a backup).";
    }

    private String exportSave(Uri uri) throws IOException {
        if (!save().isFile()) return "There is no save yet.";
        try (InputStream in = new FileInputStream(save()); OutputStream out = getContentResolver().openOutputStream(uri)) {
            if (out == null) throw new IOException("cannot write there");
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        }
        return "Save exported.";
    }

    /** Copies a picked file to `to` and returns its SHA-1 (lowercase hex). */
    private String copy(Uri uri, File to) throws IOException {
        try (InputStream in = getContentResolver().openInputStream(uri); OutputStream out = new FileOutputStream(to)) {
            if (in == null) throw new IOException("cannot open the file");
            final MessageDigest sha = MessageDigest.getInstance("SHA-1");
            final byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                sha.update(buf, 0, n);
            }
            final StringBuilder hex = new StringBuilder();
            for (byte b : sha.digest()) hex.append(String.format(Locale.US, "%02x", b));
            return hex.toString();
        } catch (java.security.NoSuchAlgorithmException e) {
            throw new IOException(e);
        }
    }
}
