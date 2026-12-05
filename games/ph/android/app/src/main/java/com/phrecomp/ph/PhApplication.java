package com.phrecomp.ph;

import android.app.Activity;

import com.ntrrecomp.engine.GameConfig;
import com.ntrrecomp.engine.NtrApplication;

import java.io.File;

public final class PhApplication extends NtrApplication {
    private static final GameConfig.RomGroup KNOWN = new GameConfig.RomGroup(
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

    @Override
    protected GameConfig createGameConfig() {
        return new GameConfig.Builder()
                .shell(BuildConfig.SHELL)
                .versionCode(BuildConfig.VERSION_CODE)
                .versionName(BuildConfig.VERSION_NAME)
                .commit(BuildConfig.COMMIT)
                .updateRepo(BuildConfig.UPDATE_REPO)
                .builtRomSha1(BuildConfig.ROM_SHA1)
                .title("The Legend of Zelda\nPhantom Hourglass")
                .shortTitle("Phantom Hourglass")
                .reportGameName("Phantom Hourglass Recomp")
                .issuesUrl("https://github.com/dguillot-gh/phantom-hourglass-recomp/issues/new")
                .updaterApkName("PhantomHourglass.apk")
                .updaterTagPrefix("ph-v")
                .updaterUserAgent("PhantomHourglassRecomp-updater")
                .logTagOpt("PHOpt")
                .logTagGame("PHGame")
                .prefsName("ph_pad")
                .romRelPath("rom/azee.nds")
                .saveRelPath("saves/azee.sav")
                .exportSaveName("PhantomHourglass.sav")
                .saveSize(512 * 1024)
                .moduleLibName("libph_game.so")
                .builderLibName("phbuild")
                .europeGameCode("AZEP")
                .gpuDefault(true)
                .romGroups(KNOWN)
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
                .backgroundFactory(c -> c.getDrawable(R.drawable.launcher_background))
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
}
