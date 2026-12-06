package com.ntrrecomp.engine;

import android.app.Activity;
import android.content.Context;
import android.graphics.drawable.Drawable;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/**
 * Per-game configuration supplied by each game app's {@link NtrApplication} so the shared Android engine module
 * stays completely game-neutral.
 */
public final class GameConfig {
    public interface Provider {
        GameConfig gameConfig();
    }

    public interface BackgroundFactory {
        Drawable create(Context c);
    }

    public interface AchievementsHandler {
        String menuLabel(File filesDir, boolean useNative);
        void show(Activity a, File filesDir, boolean useNative, Runnable onChanged);
    }

    public static final class RomGroup {
        public final String label;
        public final String[] sha1s;

        public RomGroup(String label, String[] sha1s) {
            this.label = label;
            this.sha1s = sha1s;
        }
    }

    public final String gameId;
    public final int accentColor;
    public final String mainLibName;
    public final String builderAssetDir;

    public final boolean shell;
    public final int versionCode;
    public final String versionName;
    public final String commit;
    public final String updateRepo;
    public final String builtRomSha1;

    public final String title;
    public final String shortTitle;
    public final String subtitle;
    public final String reportGameName;
    public final String issuesUrl;
    public final String updaterApkName;
    public final String updaterTagPrefix;
    public final String updaterUserAgent;
    public final String logTagOpt;
    public final String logTagGame;

    public final String prefsName;
    public final String romRelPath;
    public final String saveRelPath;
    public final String exportSaveName;
    public final int saveSize;
    public final String moduleLibName;
    public final String builderLibName;
    public final String europeGameCode;
    public final boolean gpuDefault;

    public final RomGroup[] romGroups;
    public final String allReleasesLabel;
    public final String migrateRomExample;

    public final String micSampleLabel;
    public final String buttonActionsHelp;
    public final String openglNote;
    public final String wideHelp;

    public final Class<? extends NtrLauncherActivity> launcherActivityClass;
    public final Class<? extends NtrGameActivity> gameActivityClass;
    public final BackgroundFactory backgroundFactory;
    public final AchievementsHandler achievementsHandler;

    private GameConfig(Builder b) {
        this.gameId = b.gameId != null ? b.gameId : "";
        this.accentColor = b.accentColor;
        this.mainLibName = b.mainLibName != null && !b.mainLibName.isEmpty() ? b.mainLibName : "main";
        this.builderAssetDir = b.builderAssetDir != null && !b.builderAssetDir.isEmpty()
                ? b.builderAssetDir : b.builderLibName;
        this.shell = b.shell;
        this.versionCode = b.versionCode;
        this.versionName = b.versionName;
        this.commit = b.commit;
        this.updateRepo = b.updateRepo != null ? b.updateRepo : "";
        this.builtRomSha1 = b.builtRomSha1 != null ? b.builtRomSha1 : "";

        this.title = b.title;
        this.shortTitle = b.shortTitle;
        this.subtitle = b.subtitle;
        this.reportGameName = b.reportGameName;
        this.issuesUrl = b.issuesUrl;
        this.updaterApkName = b.updaterApkName;
        this.updaterTagPrefix = b.updaterTagPrefix != null ? b.updaterTagPrefix : "";
        this.updaterUserAgent = b.updaterUserAgent;
        this.logTagOpt = b.logTagOpt;
        this.logTagGame = b.logTagGame;

        this.prefsName = b.prefsName;
        this.romRelPath = b.romRelPath;
        this.saveRelPath = b.saveRelPath;
        this.exportSaveName = b.exportSaveName;
        this.saveSize = b.saveSize;
        this.moduleLibName = b.moduleLibName;
        this.builderLibName = b.builderLibName;
        this.europeGameCode = b.europeGameCode;
        this.gpuDefault = b.gpuDefault;

        this.romGroups = b.romGroups;
        this.allReleasesLabel = b.allReleasesLabel;
        this.migrateRomExample = b.migrateRomExample;

        this.micSampleLabel = b.micSampleLabel;
        this.buttonActionsHelp = b.buttonActionsHelp;
        this.openglNote = b.openglNote;
        this.wideHelp = b.wideHelp;

        this.launcherActivityClass = b.launcherActivityClass;
        this.gameActivityClass = b.gameActivityClass;
        this.backgroundFactory = b.backgroundFactory;
        this.achievementsHandler = b.achievementsHandler;
    }

    public static GameConfig of(Context c) {
        final Context app = c.getApplicationContext();
        if (app instanceof Provider) return ((Provider) app).gameConfig();
        throw new IllegalStateException("Application must implement GameConfig.Provider: " + app);
    }

    public String versionLabel() {
        return versionName + " (" + commit + ")";
    }

    public RomGroup activeRomGroup() {
        if (shell || builtRomSha1.isEmpty() || romGroups == null) return null;
        for (RomGroup g : romGroups) {
            for (String k : g.sha1s) {
                if (k.equals(builtRomSha1)) return g;
            }
        }
        return null;
    }

    public String[] acceptedRomSha1s() {
        final RomGroup active = activeRomGroup();
        if (active != null) return active.sha1s;
        final List<String> all = new ArrayList<>();
        if (romGroups != null) {
            for (RomGroup g : romGroups) {
                for (String k : g.sha1s) all.add(k);
            }
        }
        return all.toArray(new String[0]);
    }

    public boolean isSupportedRom(String sha1) {
        if (sha1 == null) return false;
        for (String k : acceptedRomSha1s()) {
            if (k.equals(sha1)) return true;
        }
        return false;
    }

    public String activeReleaseLabel() {
        final RomGroup active = activeRomGroup();
        return active != null ? active.label : allReleasesLabel;
    }

    public String romHelpText() {
        return "Choose your own dump of " + shortTitle + " (" + activeReleaseLabel() + "). "
                + (shell ? "The game is then built from it on this phone. "
                : "It must match the release this APK was built for. ")
                + "It is copied into the app's storage; nothing from the game is downloaded. "
                + "A save from melonDS (.sav) can be imported afterwards under Save file.";
    }

    public String unsupportedRomMessage(String sha1) {
        return "That file is not a supported " + shortTitle + " dump (" + activeReleaseLabel() + ")."
                + "\nThis file's SHA-1: " + sha1;
    }

    public static final class Builder {
        private String gameId = "";
        private int accentColor = 0xFFF5A524;
        private String mainLibName = "main";
        private String builderAssetDir = "";

        private boolean shell;
        private int versionCode;
        private String versionName = "0.1.0";
        private String commit = "local";
        private String updateRepo = "";
        private String builtRomSha1 = "";

        private String title = "";
        private String shortTitle = "";
        private String subtitle = "Nintendo DS \u00b7 native Android port";
        private String reportGameName = "";
        private String issuesUrl = "";
        private String updaterApkName = "";
        private String updaterTagPrefix = "";
        private String updaterUserAgent = "";
        private String logTagOpt = "NtrOpt";
        private String logTagGame = "NtrGame";

        private String prefsName = "ntr_pad";
        private String romRelPath = "rom/game.nds";
        private String saveRelPath = "saves/game.sav";
        private String exportSaveName = "game.sav";
        private int saveSize = 512 * 1024;
        private String moduleLibName = "libgame.so";
        private String builderLibName = "ntrbuild";
        private String europeGameCode = "";
        private boolean gpuDefault = true;

        private RomGroup[] romGroups = new RomGroup[0];
        private String allReleasesLabel = "USA or Europe";
        private String migrateRomExample = "your patched dump";

        private String micSampleLabel = "Blow sample button";
        private String buttonActionsHelp = "";
        private String openglNote = "";
        private String wideHelp = "With OpenGL or Compute, shows more of the world at the sides.";

        private Class<? extends NtrLauncherActivity> launcherActivityClass;
        private Class<? extends NtrGameActivity> gameActivityClass;
        private BackgroundFactory backgroundFactory;
        private AchievementsHandler achievementsHandler;

        public Builder gameId(String v) { gameId = v; return this; }
        public Builder accentColor(int v) { accentColor = v; return this; }
        public Builder mainLibName(String v) { mainLibName = v; return this; }
        public Builder builderAssetDir(String v) { builderAssetDir = v; return this; }

        public Builder shell(boolean v) { shell = v; return this; }
        public Builder versionCode(int v) { versionCode = v; return this; }
        public Builder versionName(String v) { versionName = v; return this; }
        public Builder commit(String v) { commit = v; return this; }
        public Builder updateRepo(String v) { updateRepo = v; return this; }
        public Builder builtRomSha1(String v) { builtRomSha1 = v; return this; }

        public Builder title(String v) { title = v; return this; }
        public Builder shortTitle(String v) { shortTitle = v; return this; }
        public Builder subtitle(String v) { subtitle = v; return this; }
        public Builder reportGameName(String v) { reportGameName = v; return this; }
        public Builder issuesUrl(String v) { issuesUrl = v; return this; }
        public Builder updaterApkName(String v) { updaterApkName = v; return this; }
        public Builder updaterTagPrefix(String v) { updaterTagPrefix = v; return this; }
        public Builder updaterUserAgent(String v) { updaterUserAgent = v; return this; }
        public Builder logTagOpt(String v) { logTagOpt = v; return this; }
        public Builder logTagGame(String v) { logTagGame = v; return this; }

        public Builder prefsName(String v) { prefsName = v; return this; }
        public Builder romRelPath(String v) { romRelPath = v; return this; }
        public Builder saveRelPath(String v) { saveRelPath = v; return this; }
        public Builder exportSaveName(String v) { exportSaveName = v; return this; }
        public Builder saveSize(int v) { saveSize = v; return this; }
        public Builder moduleLibName(String v) { moduleLibName = v; return this; }
        public Builder builderLibName(String v) { builderLibName = v; return this; }
        public Builder europeGameCode(String v) { europeGameCode = v; return this; }
        public Builder gpuDefault(boolean v) { gpuDefault = v; return this; }

        public Builder romGroups(RomGroup... v) { romGroups = v; return this; }
        public Builder allReleasesLabel(String v) { allReleasesLabel = v; return this; }
        public Builder migrateRomExample(String v) { migrateRomExample = v; return this; }

        public Builder micSampleLabel(String v) { micSampleLabel = v; return this; }
        public Builder buttonActionsHelp(String v) { buttonActionsHelp = v; return this; }
        public Builder openglNote(String v) { openglNote = v; return this; }
        public Builder wideHelp(String v) { wideHelp = v; return this; }

        public Builder launcherActivityClass(Class<? extends NtrLauncherActivity> v) { launcherActivityClass = v; return this; }
        public Builder gameActivityClass(Class<? extends NtrGameActivity> v) { gameActivityClass = v; return this; }
        public Builder backgroundFactory(BackgroundFactory v) { backgroundFactory = v; return this; }
        public Builder achievementsHandler(AchievementsHandler v) { achievementsHandler = v; return this; }

        public GameConfig build() { return new GameConfig(this); }
    }
}
