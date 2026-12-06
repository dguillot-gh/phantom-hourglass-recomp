package com.phantomtracks.app;

import android.app.Activity;
import android.app.AlertDialog;
import android.graphics.drawable.GradientDrawable;

import com.ntrrecomp.engine.GameConfig;
import com.ntrrecomp.engine.GameRegistry;
import com.ntrrecomp.engine.NtrApplication;
import com.phrecomp.ph.PhAchievementsUi;
import com.strecomp.st.LauncherArt;

import java.io.File;

public final class SuiteApplication extends NtrApplication {
    private static final GameConfig.RomGroup PH_KNOWN = new GameConfig.RomGroup(
            "USA or Europe, clean or patched",
            new String[] {
                    "4c8f52dd719918bbcd46e73a8bae8628139c1b85",
                    "106ea240a9247d36dda67336439667898abbb98e",
                    "7e0d26d143992f1eee182b24f1abb9e7f038eacf",
                    "2e61c66d449c64e4d79a4b8694712803f45878c1",
                    "8915d99da2dd99bd2c05bc7a79fd2660a5e8ce5e",
                    "02be55db55cf254bd064d2b3eb368b92a5b4156d",
                    "8e3bbda6056c47f06fecf1a06d9f144a19283d88",
            });

    private static final GameConfig.RomGroup ST_USA = new GameConfig.RomGroup(
            "USA: clean, D-pad patch, or D-pad + QoL patch v0.9c",
            new String[] {
                    "1f0921b5e99db9d92d24710f1b004e4f3c997b73",
                    "6a63d88702c34da626e273dfca4931d52ac4551b",
                    "6896c1db2b3a725cb991f711a875fc2228b7620e",
            });
    private static final GameConfig.RomGroup ST_EUROPE = new GameConfig.RomGroup(
            "Europe, Revision 0",
            new String[] {
                    "9e99cc803a14ce038eb908db585431f8254f09ee",
                    "25754d08acf6d38b1faf79d2817a798e740dacd1",
                    "573c95f60bc0a1e6d00076066dbf84cbd2cf52c5",
            });
    private static final GameConfig.RomGroup ST_EUROPE_REV1 = new GameConfig.RomGroup(
            "Europe, Revision 1",
            new String[] {
                    "dcb221a89acb894503a461c2c7d4cfdad9a06b68",
                    "b9096f46e9163750a9e3f6c2fc0758e6094b6135",
                    "b0288a880498c12508e53f4373085eb88955e14b",
                    "4efbff9a263fe622f3f7e7cfb7bea8046b86e57d",
                    "52d7f22255d5d86fc40d3a43c7de969e0365ff7d",
            });

    @Override
    protected GameConfig createGameConfig() {
        return new GameConfig.Builder()
                .gameId("ph")
                .accentColor(0xFFF5A524)
                .mainLibName("ph_main")
                .builderLibName("ntrbuild")
                .builderAssetDir("ntrbuild")
                .shell(true)
                .versionCode(BuildConfig.VERSION_CODE)
                .versionName(BuildConfig.VERSION_NAME)
                .commit(BuildConfig.COMMIT)
                .updateRepo(BuildConfig.UPDATE_REPO)
                .title("The Legend of Zelda\nPhantom Hourglass")
                .shortTitle("Phantom Hourglass")
                .reportGameName("Phantom Hourglass (Phantom Tracks)")
                .issuesUrl("https://github.com/dguillot-gh/phantom-tracks/issues/new")
                .updaterApkName("PhantomTracks.apk")
                .updaterTagPrefix("suite-v")
                .updaterUserAgent("PhantomTracks-updater")
                .logTagOpt("PHOpt")
                .logTagGame("PHGame")
                .prefsName("ph_pad")
                .romRelPath("rom/azee.nds")
                .saveRelPath("saves/azee.sav")
                .exportSaveName("PhantomHourglass.sav")
                .saveSize(512 * 1024)
                .moduleLibName("libph_game.so")
                .europeGameCode("AZEP")
                .gpuDefault(true)
                .romGroups(PH_KNOWN)
                .allReleasesLabel("USA or Europe, clean or patched")
                .migrateRomExample("your D-pad patched dump")
                .micSampleLabel("Blow sample button")
                .buttonActionsHelp("A talks, picks up and attacks what is in front of Link; B swings the sword, "
                        + "Y + B spins, A + a direction rolls, the D-pad runs (Y + D-pad walks), Select + D-pad opens the menus. "
                        + "Works with a controller and the on-screen buttons. (A ROM with a D-pad patch keeps its own.)")
                .openglNote("Compute draws the game at higher resolution with accurate 3D. OpenGL is much faster on older "
                        + "phones, but some 3D can flicker. Software uses the DS's native picture.")
                .wideHelp("With OpenGL or Compute, shows more of the world at the sides. Some objects may appear late at the edges.")
                .launcherActivityClass(LauncherActivity.class)
                .gameActivityClass(GameActivity.class)
                .backgroundFactory(c -> new GradientDrawable(
                        GradientDrawable.Orientation.TOP_BOTTOM, new int[] {0xFF0B1630, 0xFF0E3550, 0xFF061522}))
                .achievementsHandler(new GameConfig.AchievementsHandler() {
                    @Override
                    public String menuLabel(File filesDir, boolean useNative) {
                        return "Achievements (" + PhAchievementsUi.summaryText(filesDir, useNative) + ")";
                    }

                    @Override
                    public void show(Activity a, File filesDir, boolean useNative, Runnable onChanged) {
                        PhAchievementsUi.showDialog(a, filesDir, useNative, onChanged);
                    }
                })
                .build();
    }

    @Override
    protected GameRegistry createGameRegistry() {
        final GameConfig ph = createGameConfig();
        final GameConfig st = new GameConfig.Builder()
                .gameId("st")
                .accentColor(0xFF38BDF8)
                .mainLibName("st_main")
                .builderLibName("ntrbuild")
                .builderAssetDir("ntrbuild")
                .shell(true)
                .versionCode(BuildConfig.VERSION_CODE)
                .versionName(BuildConfig.VERSION_NAME)
                .commit(BuildConfig.COMMIT)
                .updateRepo(BuildConfig.UPDATE_REPO)
                .title("The Legend of Zelda\nSpirit Tracks")
                .shortTitle("Spirit Tracks")
                .reportGameName("Spirit Tracks (Phantom Tracks)")
                .issuesUrl("https://github.com/dguillot-gh/phantom-tracks/issues/new")
                .updaterApkName("PhantomTracks.apk")
                .updaterTagPrefix("suite-v")
                .updaterUserAgent("PhantomTracks-updater")
                .logTagOpt("STOpt")
                .logTagGame("STGame")
                .prefsName("st_pad")
                .romRelPath("rom/bkie.nds")
                .saveRelPath("saves/bkie.sav")
                .exportSaveName("SpiritTracks.sav")
                .saveSize(1024 * 1024)
                .moduleLibName("libst_game.so")
                .europeGameCode("BKIP")
                .gpuDefault(true)
                .romGroups(ST_USA, ST_EUROPE, ST_EUROPE_REV1)
                .allReleasesLabel("USA or Europe, clean or patched")
                .migrateRomExample("your D-pad + QoL patched dump")
                .micSampleLabel("Blow button (the Spirit Flute)")
                .buttonActionsHelp("On the field the D-pad runs (Y + D-pad walks), A talks and picks up, A + a "
                        + "direction rolls, B swings the sword. On the game's screens, in a conversation and on the train, the "
                        + "D-pad or stick moves a pointer: A touches there (hold to drag), B taps the back arrow. Works with a "
                        + "controller and the on-screen buttons. (A ROM with a D-pad patch keeps its own.)")
                .openglNote("Compute draws the game at higher resolution with accurate 3D. OpenGL is much faster on older "
                        + "phones. Software uses the DS's native picture.")
                .wideHelp("With OpenGL or Compute, shows more of the world at the sides.")
                .launcherActivityClass(LauncherActivity.class)
                .gameActivityClass(GameActivity.class)
                .backgroundFactory(c -> new LauncherArt())
                .achievementsHandler(new GameConfig.AchievementsHandler() {
                    @Override
                    public String menuLabel(File filesDir, boolean useNative) {
                        return "Achievements (coming soon)";
                    }

                    @Override
                    public void show(Activity a, File filesDir, boolean useNative, Runnable onChanged) {
                        new AlertDialog.Builder(a, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                                .setTitle("Achievements")
                                .setMessage("Coming soon: achievements for Spirit Tracks are on the way.")
                                .setPositiveButton("OK", null)
                                .show();
                    }
                })
                .build();
        return new GameRegistry(ph, st);
    }
}
