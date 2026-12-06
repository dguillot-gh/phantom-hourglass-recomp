package com.strecomp.st;

import android.app.Activity;
import android.app.AlertDialog;

import com.ntrrecomp.engine.GameConfig;
import com.ntrrecomp.engine.NtrApplication;

import java.io.File;

public final class StApplication extends NtrApplication {
    private static final GameConfig.RomGroup USA = new GameConfig.RomGroup(
            "USA: clean, D-pad patch, or D-pad + QoL patch v0.9c",
            new String[] {
                    "1f0921b5e99db9d92d24710f1b004e4f3c997b73",
                    "6a63d88702c34da626e273dfca4931d52ac4551b",
                    "6896c1db2b3a725cb991f711a875fc2228b7620e",
            });
    private static final GameConfig.RomGroup EUROPE = new GameConfig.RomGroup(
            "Europe, Revision 0",
            new String[] {
                    "9e99cc803a14ce038eb908db585431f8254f09ee",
                    "25754d08acf6d38b1faf79d2817a798e740dacd1",
                    "573c95f60bc0a1e6d00076066dbf84cbd2cf52c5",
            });
    private static final GameConfig.RomGroup EUROPE_REV1 = new GameConfig.RomGroup(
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
                .shell(BuildConfig.SHELL)
                .versionCode(BuildConfig.VERSION_CODE)
                .versionName(BuildConfig.VERSION_NAME)
                .commit(BuildConfig.COMMIT)
                .updateRepo(BuildConfig.UPDATE_REPO)
                .builtRomSha1(BuildConfig.ROM_SHA1)
                .title("The Legend of Zelda\nSpirit Tracks")
                .shortTitle("Spirit Tracks")
                .reportGameName("Spirit Tracks Recomp")
                .issuesUrl("https://github.com/dguillot-gh/spirit-tracks-recomp/issues/new")
                .updaterApkName("SpiritTracks.apk")
                .updaterTagPrefix("st-v")
                .updaterUserAgent("SpiritTracksRecomp-updater")
                .logTagOpt("STOpt")
                .logTagGame("STGame")
                .prefsName("st_pad")
                .romRelPath("rom/bkie.nds")
                .saveRelPath("saves/bkie.sav")
                .exportSaveName("SpiritTracks.sav")
                .saveSize(1024 * 1024)
                .moduleLibName("libst_game.so")
                .builderLibName("stbuild")
                .europeGameCode("BKIP")
                .gpuDefault(true)
                .romGroups(USA, EUROPE, EUROPE_REV1)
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
    }
}
