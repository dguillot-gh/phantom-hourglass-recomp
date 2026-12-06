# Phantom Tracks — Universal Launcher

One app for **The Legend of Zelda: Phantom Hourglass** and **The Legend of Zelda: Spirit Tracks** on Windows, Linux, and Android. Each game is optional: install only the game(s) you own a ROM for, while keeping each game's saves, save states, and runtime process isolated.

> **No game data is included.** Each game is compiled from your own `.nds` dump on your own PC or phone.

## Download and Play

### Windows
1. Download and extract `PhantomTracks-windows.zip`.
2. Run `PhantomTracks.exe` (keep `PhantomHourglass.exe` and `SpiritTracks.exe` in the same folder).
3. Pick **PH** or **ST** on the left rail, click **INSTALL** (or drag and drop your `.nds` ROM onto the window), wait for the first-run build, and click **PLAY**.

### Linux (`x86_64`)
1. Download `PhantomTracks-x86_64.AppImage` and make it executable (`chmod +x PhantomTracks-x86_64.AppImage`).
2. Run it, select **PH** or **ST**, pick or drop your `.nds` ROM, and play.

*(macOS POSIX data paths are wired in; full macOS packaging arrives with Phase 3.1.)*

### Android
1. Install `PhantomTracks.apk`.
2. Switch between **Phantom Hourglass** and **Spirit Tracks** at the top of the launcher.
3. Tap **Choose game ROM (.nds)…** for the game(s) you own and build on-device.

## Moving Existing Installs (One-Time Migration)

- **PC (Windows / Linux)**: On first launch, `PhantomTracks` checks for existing standalone data folders (`%APPDATA%\PH-Recomp\PhantomHourglass`, `%APPDATA%\ST-Recomp\SpiritTracks`, or `~/.local/share/...`) and offers a one-click **Import existing** copy (non-destructive: your standalone installs continue to work).
- **Android**:
  - If your standalone app and `PhantomTracks` share the same signing key, tap **Move from standalone app** inside `PhantomTracks` to copy saves, save states, settings, and ROM directly.
  - If signing keys differ, tap **Move to suite** in the standalone PH/ST app to export a `.zip` save bundle (saves, states, and settings — never the ROM), then tap **Move from standalone app → Import .zip bundle…** in `PhantomTracks` and pick your `.nds` ROM.

## Data Isolation

- **PC**: `%APPDATA%\PhantomTracks\games\<ph|st>\` (`~/.local/share/PhantomTracks/games/<ph|st>/` on Linux), with shared display defaults in `shared.ini`.
- **Android**: `files/games/<ph|st>/` inside `com.phantomtracks.app`, with each game running in its own `:game` process.
- **Uninstalling a game**: removes the ROM and compiled game module while keeping your saves and save states unless you explicitly choose to delete them.

## Building from Source

```powershell
# PC (from VS x64 Developer Command Prompt)
py -3.15 suite/scripts/build.py pc --tests --with-runtimes

# Android (.test package for side-by-side testing)
py -3.15 suite/scripts/build.py android --task assembleDebug --test-suffix
```
