# Phantom Hourglass Recomp

[![Build](https://github.com/dguillot-gh/phantom-hourglass-recomp/actions/workflows/windows-exe.yml/badge.svg?branch=main)](https://github.com/dguillot-gh/phantom-hourglass-recomp/actions/workflows/windows-exe.yml)
[![Latest release](https://img.shields.io/github/v/release/dguillot-gh/phantom-hourglass-recomp?include_prereleases&label=release)](https://github.com/dguillot-gh/phantom-hourglass-recomp/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/dguillot-gh/phantom-hourglass-recomp/total)](https://github.com/dguillot-gh/phantom-hourglass-recomp/releases)
[![Open issues](https://img.shields.io/github/issues/dguillot-gh/phantom-hourglass-recomp)](https://github.com/dguillot-gh/phantom-hourglass-recomp/issues)
[![License](https://img.shields.io/github/license/dguillot-gh/phantom-hourglass-recomp)](LICENSE)
[![Discord](https://img.shields.io/badge/Discord-join-5865F2?logo=discord&logoColor=white)](https://discord.gg/P3nqgTarW)
[![Roadmap](https://img.shields.io/badge/roadmap-project%20board-2ea44f?logo=github)](https://github.com/users/dguillot-gh/projects/3)

A native port of **The Legend of Zelda: Phantom Hourglass** (Nintendo DS) to Windows, Linux and Android. The game's
ARM9 code is statically recompiled to C and compiled ahead of time instead of emulated; the rest of the DS comes from
[melonDS](https://github.com/melonDS-emu/melonDS).

https://discord.gg/P3nqgTarW - discord link here

For anyone who wants to join. 

> **No game data is included.** The game is built from your own dump, on your own PC or phone. The downloads
> (`PhantomHourglass.exe`, `PhantomHourglass.apk`) contain only the program. If you build it yourself (below), please
> don't share what you make: that game folder and APK contain the game.

<p>
  <img src="docs/images/pc-16x9-gpu.jpg" width="100%" alt="PC: a temple room in 16:9 with the GPU renderer at 8x">
</p>
<p>
  <img src="docs/images/phone-16x9-compute-4x.png" width="49%" alt="Phone: 16:9 rendering with Compute at 4x">
  <img src="docs/images/pc-menu.jpg" width="49%" alt="PC: the side menu (F1) over the game">
</p>
<p>
  <img src="docs/images/phone-minimap-temple.jpg" width="100%" alt="Phone: 21:9 in the Temple of the Ocean King, with the minimap of the floor map and sand timer in the corner">
</p>

## Features

- Software, OpenGL and Compute renderers, up to 8x on PC and 4x on Android
- Widescreen (16:9 and 21:9) with Compute
- HD dialogue text (vector font at screen resolution)
- 67 offline achievements with a Trophies viewer (matching RetroAchievements set #14323)
- 12 save-state slots, plus Continue from where you quit
- Language selector: English, French and Spanish, plus German and Italian on Europe dumps
- Touch, keyboard and gamepad; mic and blow buttons
- Full controller play **with no ROM patch needed**: the port does what StraDaMa's D-pad patch does in the game's own
  code, on a clean dump of either release. D-pad or left stick runs (a light push walks), B slashes, Y + B or X spins,
  A + a direction rolls, A talks to, reads or picks up whoever or whatever is in front of Link, A or B turns a message's
  page. Where Link cannot move (menus, the map, the Collection, a conversation's choices) a pointer appears on the touch
  screen: the D-pad or stick moves it, A touches (hold to drag or draw), B taps the back arrow. Holding L or R (an item
  out) brings the pointer to Link to draw the boomerang's path or aim. With one screen shown, the touch screen comes up
  while the pointer is in use. Select + D-pad opens the game's own screens, Select alone the Collection.
- **Controls** setting (Buttons): *Auto* (a controller in use brings the pointer and hides the phone's on-screen
  buttons; a touch brings them back), *Controller* (always: handhelds with built-in controls such as the AYN Thor or
  Odin), *Touch* (never). Xbox button layout by default (the button labelled A is the DS's A); Nintendo is a choice.
- Android: movable on-screen controls, portrait mode with both screens stacked
- Android: dual-screen handhelds (AYN Thor, Ayaneo Pocket DS, a dual-screen add-on) or a TV: one DS screen on each
  display (on by default when a second display exists; ≡ menu → Display or the start screen's Settings: *Dual screen*,
  *Second display shows*, *Touch screen* for the AYN Thor). Phones with one screen are unchanged. Not yet tried on such a device.
- Android: a minimap of the other screen in the bottom-left corner (landscape), like a game's corner map: tap it to
  swap the screens, hold it to move it, pinch it to resize it, or hide it with the MAP button. It moves above dialogue
  boxes and hides in cutscenes.
- Temple of the Ocean King floor checkpoints: every floor Link reaches is remembered, and 1F's stairs down can take
  him straight to any of them (see below)

Tested devices and fps measurements: [docs/TESTED.md](docs/TESTED.md).

Ideas and features being considered next: [docs/WISHLIST.md](docs/WISHLIST.md).

## Download and play

No building needed: download the program from the [Releases](../../releases) page and bring your own dump (any one
from the table below).

- **Windows:** download `PhantomHourglass.exe`, run it and select your ROM. The game is built on your PC from it, once
  (about a minute); nothing from the game is downloaded.
- **Android (8+, arm64):** install `PhantomHourglass.apk`, open it, choose your ROM, and the game is built on the phone
  (about a minute). Later versions install over it and keep your saves.

**Controller:** a clean dump is all you need: the D-pad patch's controls (and more) are built in. A dump with the
D-pad patch still works and keeps the patch's own controls.

## The launcher, changing the ROM, starting over (Windows)

After the first build, `PhantomHourglass.exe` opens a launcher before the game. The game page has **CONTINUE** (where you last quit) or
**PLAY**, and **Start game** (from the title screen). The cog opens Settings, which has two tabs. **Display** holds the
main settings: screen, renderer, resolution, 3D textures, widescreen, fullscreen and HD text. The in-game menu (F1 or
Esc) has the rest. **Game files** has **Change ROM...** (pick another dump: the game is built again from it, saves
kept), **Rebuild game** (from the kept ROM) and **Open folder** (the data folder). The X quits. Mouse, keyboard
(arrows, Enter, Esc) and gamepad (D-pad, A, B, shoulder buttons) all work. `--no-launcher` starts the game straight away; `--setup` builds again from the command line.

Everything lives in the data folder (the launcher's Settings, **Game files**, **Open folder** opens it):

- `%APPDATA%\PH-Recomp\PhantomHourglass` (paste it into Explorer's address bar), or
- `data\` next to the exe when a file named `portable.txt` is next to it (a portable copy, e.g. on a USB stick).

| Folder / file | What it is | Starting over |
|---|---|---|
| `game\` | the game built from your ROM (`ph_game.dll`, `ph_game.id`) | delete: it is built again at the next start |
| `rom\` | the copy of your ROM it was built from (`azee.nds` or `azep.nds`) | delete to be asked for a ROM again |
| `saves\` | your in-game save (`azee.sav` / `azep.sav`) | **keep** |
| `states\` | save states and the Continue state | keep (delete only to drop them) |
| `settings.ini` | settings | delete to go back to the defaults |

To start over with a different ROM by hand: close the game, delete `game\` and `rom\`, start `PhantomHourglass.exe` and select
the new dump. Your saves stay.

Save states and the in-game save: a save state holds the game's save as it was when the state was made, so loading a state (or Continue) brings that save back with it. Your save file changes only when you save in the game after loading, and the file from before is kept as `saves\azee.sav.bak-before-state`.

**Replacing the save file by hand** (copying another `azee.sav` into `saves\`): close the game first, then also move the Continue state out of `states\` (`resume.state` and the files next to it), or Continue will bring the old save back. Start the game with **START GAME** and load your file from the title screen. (On Android, the launcher's Save file import does this for you.)

## What you need

- Your own dump. Supported (checked by SHA-1):

  | Dump | SHA-1 |
  |---|---|
  | USA | `4c8f52dd719918bbcd46e73a8bae8628139c1b85` |
  | USA (PT-BR) | `106ea240a9247d36dda67336439667898abbb98e` |
  | USA, D-pad patch | `7e0d26d143992f1eee182b24f1abb9e7f038eacf` |
  | USA, D-pad patch (PT-BR) | `2e61c66d449c64e4d79a4b8694712803f45878c1` |
  | USA, Button controls patch | `8915d99da2dd99bd2c05bc7a79fd2660a5e8ce5e` |
  | Europe | `02be55db55cf254bd064d2b3eb368b92a5b4156d` |
  | Europe, D-pad patch | `8e3bbda6056c47f06fecf1a06d9f144a19283d88` |

  A clean dump is the one to use: the D-pad patch's controls are built in. Patched dumps still work, with the
  patch's own controls. Controller play is tested on the USA release; Europe uses the same code at its own addresses
  (reports welcome).
- Windows 10/11 64-bit or Linux, about 10 GB of disk, and an OpenGL 3.3 GPU for the GPU renderer.
- For Android: an Android 8+ arm64 phone (OpenGL ES 3.2 for the GPU renderer) and a USB cable.

## Quick start (new to this?)

You build the game on a Windows PC from your own copy of the game. It takes about an hour the first time, mostly
waiting. Step by step:

1. **Install Git** (to download this project): open the Start menu, type `PowerShell`, open it, and paste this line
   (right-click pastes), then press Enter:
   ```powershell
   winget install --id Git.Git -e
   ```
   Close PowerShell and open it again afterwards.
2. **Make a folder for everything**, for example `C:\Games\ph-workspace`, and inside it a folder named `roms`. Put
   your Phantom Hourglass dump in `roms` (any file name).
3. **Download the project** into that folder. In PowerShell, paste these two lines (change the path if you used another
   folder):
   ```powershell
   cd C:\Games\ph-workspace
   git clone --recurse-submodules https://github.com/dguillot-gh/phantom-hourglass-recomp.git ph-recomp
   ```
   Don't use GitHub's green "Download ZIP" button: the ZIP leaves out melonDS, and the build then fails.
   The folder should now look like this:
   ```
   C:\Games\ph-workspace\
     ph-recomp\           (the project)
     roms\your-dump.nds   (your game)
   ```
4. **Build it** (installs the build tools the first time; Windows asks for admin once):
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File ph-recomp\scripts\RUN-ALL.ps1
   ```
   When it says it's done, open `C:\Games\ph-workspace\games\PhantomHourglass\` and double-click
   `PhantomHourglass.exe` (`PLAY.cmd` does the same). That folder is the whole game: move it anywhere you like.
5. **For an Android phone:**
   - Turn on USB debugging once: Settings → About phone → tap **Build number** seven times; then Settings → System →
     Developer options → **USB debugging** on.
   - Plug the phone into the PC with a USB cable and tap **Allow** on the phone when it asks.
   - In the same PowerShell window:
     ```powershell
     powershell -NoProfile -ExecutionPolicy Bypass -File ph-recomp\scripts\RUN-ANDROID.ps1
     ```
     It builds the app, installs it and copies your game in. Without a cable, add `-NoPhone`: it only makes the app (in
     `apks\`); copy that file to the phone, tap it to install, and pick your ROM on the app's start screen.

**If something goes wrong:** the script stops with a `FAIL` line that says what's missing. Every step's full output is
in the `logs\` folder; attach the newest log when you [open an issue](../../issues). Don't attach your ROM.

## Building

The short version, for people who already use Git and PowerShell.


Put the repository and your ROM side by side:

```
workspace/
  ph-recomp/          (this repository)
  roms/your-dump.nds  (any name)
```

**Windows**

```powershell
git clone --recurse-submodules <this repository> ph-recomp
powershell -NoProfile -ExecutionPolicy Bypass -File ph-recomp\scripts\RUN-ALL.ps1
```

This installs the build tools, builds the game and makes a `PhantomHourglass\` folder; run its `PLAY.cmd`. For the phone,
run `scripts\RUN-ANDROID.ps1` next. Every script takes `-DryRun`. Details and what each script changes on your PC:
[scripts/README.md](scripts/README.md).

**Linux**

```sh
nix develop --command ./scripts/build-linux.sh
nix develop --command games/PhantomHourglass/play.sh
```

Without Nix, install CMake 3.28+, Ninja, GCC and SDL3's build dependencies, then run `./scripts/build-linux.sh --rom
<path>`. Details: [scripts/README-LINUX.md](scripts/README-LINUX.md).

## Controls

**PC:** mouse is the stylus. Arrows = D-pad, X/Z/S/A = A/B/X/Y, Q/W = L/R, Enter/Right Shift = Start/Select.
M = mic (shout), N = blow, C = close the lid. F1 or Esc opens the menu. F5/F8 save/load a state, F9 continues.
Tab/F2 switch screens, F11 fullscreen, \` (hold) fast-forward. Gamepads work too.

**Gamepad (PC and Android):** see Features for Link's moves and the pointer. Start taps the game's Menu button (on the touch screen), Select + Start (either first) opens or closes the menu, L3 swaps the screen shown, R3 blows into the microphone. In the menu: D-pad, A to choose, B to close, L / R for the settings' categories (Display, Graphics, Game, Dev), Select for the next page.

**Android:** touch is the stylus. The small buttons are the menu (≡), TOP (top screen), ⟳ (portrait), MAP (the minimap), MIC, BLOW and
LID.
The menu has the renderer, save states and "Move and resize controls".

**Temple of the Ocean King checkpoints:** every floor Link walks down to is remembered (in `temple_floors.txt`, in
the data folder). Once he has been past B1, the Entry Hall (before 1F) shows *1F Stairs Down: B1 (L)* at the top of
the screen: press L to step through the floors reached (B1, then the deeper ones). Then go down to 1F as usual, where
the sand timer starts, and 1F's stairs down lead to the floor picked instead of B1. Link arrives as if he had come
down that floor's own stairs: the floor starts fresh, and keys from floors above are not carried down. L is used only
while the picker is shown; R and everything else go to the game. The floors are kept for every save file alike.

## Testing and reporting issues

Known issues and the devices it's been tested on are in [docs/TESTED.md](docs/TESTED.md).

What is planned, being worked on and in testing, for both this game and its sister project, is on the public
[project board](https://github.com/users/dguillot-gh/projects/3) (filter it by game or area).

Found a bug? The quickest way is **Report a bug**: in the PC launcher's settings (Game files) or the in-game menu
(F1 / Esc), on the phone in the launcher or the game's ≡ menu. It writes one text file with the app version, the ROM's
release and SHA-1 (never the ROM itself), your system and GPU, your settings, the game build's logs and the end of the
program's log.

- **PC:** the file (`bug-report-<date>.txt`) is saved in the data folder (`%APPDATA%\PH-Recomp\PhantomHourglass`, or `data\` beside the
  program with `portable.txt`), the folder opens, and so does a GitHub "new issue" page with a short summary filled in:
  describe what happened and drag the file into it. The program's own log is `log.txt` in the same folder.
- **Phone:** the share sheet opens with the file attached: send it by email, Discord, Drive, or post it on GitHub.

**Slowdowns or stutter?** Every report includes the frame timing of the last two minutes of play (`perf.txt`: one
line a second with the frame rate and where each frame's time went). For more detail, turn on the **Performance log**
first: on the PC in the launcher's settings (*Performance log (developer)*), on the phone in the launcher's Settings,
*Developer options*. Then play the slow part, and send a report: the log then has every slow frame as well.

Or [open an issue](../../issues) yourself and include:

- **Where:** PC (Windows or Linux) or phone, with the phone model
- **Settings:** renderer (Software, OpenGL or Compute), resolution, widescreen on or off
- **Dump:** USA or Europe, clean or D-pad patch
- **Controls:** touch, keyboard, or which controller (and the Controls setting)
- **What happened:** the steps to get there, plus a screenshot or a save state if you can
- **Logs:** `log.txt` in the data folder (above), or for build problems the log in the workspace's `logs/` folder.

Please don't attach your ROM or any game files.

**For contributors:** the unit tests need no ROM. After building, run `ctest --preset release` (Windows) or
`ctest --preset linux-release` (Linux). On Windows, `scripts\4-TEST.ps1` also plays the game for a minute as a smoke
test. Before a PR that touches settings or menus, check both the PC menu and the Android menu and settings.

## How it works

`ntr-recomp` turns the ROM's functions into C, which compiles into a game module that `ntr-runtime` runs natively,
with melonDS providing the rest of the DS hardware. Porting notes: [PH-PORT.md](PH-PORT.md).

## Credits and licence

Recompiler and runtime from [FFCCEOT-Recomp](https://github.com/JonathanDC64/FFCCEOT-Recomp) by JonathanDC64; DS
hardware from [melonDS](https://github.com/melonDS-emu/melonDS); function boundaries from the
[zeldaret/ph](https://github.com/zeldaret/ph) decompilation. Details in [NOTICE.md](NOTICE.md).

GPL-3.0 ([LICENSE](LICENSE)). *The Legend of Zelda: Phantom Hourglass* is © Nintendo; this project is not affiliated
with or endorsed by Nintendo.
