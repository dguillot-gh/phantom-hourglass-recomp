# Spirit Tracks Recomp

[![Build](https://github.com/dguillot-gh/phantom-tracks/actions/workflows/build-st.yml/badge.svg?branch=main)](https://github.com/dguillot-gh/phantom-tracks/actions/workflows/build-st.yml)
[![Latest release](https://img.shields.io/github/v/release/dguillot-gh/phantom-tracks?include_prereleases&label=release)](https://github.com/dguillot-gh/phantom-tracks/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/dguillot-gh/phantom-tracks/total)](https://github.com/dguillot-gh/phantom-tracks/releases)
[![Open issues](https://img.shields.io/github/issues/dguillot-gh/phantom-tracks)](https://github.com/dguillot-gh/phantom-tracks/issues)
[![License](https://img.shields.io/github/license/dguillot-gh/phantom-tracks)](../../LICENSE)
[![Discord](https://img.shields.io/badge/Discord-join-5865F2?logo=discord&logoColor=white)](https://discord.gg/P3nqgTarW)
[![Roadmap](https://img.shields.io/badge/roadmap-project%20board-2ea44f?logo=github)](https://github.com/users/dguillot-gh/projects/3)

A native port of **The Legend of Zelda: Spirit Tracks** (Nintendo DS) to Windows and Android. The game's ARM9 code
(the main program and all 114 overlays, about 32,500 functions) is statically recompiled to C and compiled ahead of
time instead of emulated; the rest of the DS comes from [melonDS](https://github.com/melonDS-emu/melonDS). It is the
sister project of [phantom-hourglass-recomp](https://github.com/dguillot-gh/phantom-hourglass-recomp): the same engine,
program and Android app, set up for Spirit Tracks.

https://discord.gg/P3nqgTarW - discord link here

For anyone who wants to join. 

> **Universal Launcher:** Want Phantom Hourglass and Spirit Tracks in one app? See [Phantom Tracks (`suite/`)](../../suite/README.md) — you can import your existing saves with one click.

> **No game data is included.** You build the game from your own dump. Please don't share the builds you make: the
> game folder and the APK contain the game.

![Spirit Tracks Recomp on an Android phone at 21:9, with HD text and the minimap in the corner](docs/images/phone-21x9-minimap.jpg)

*On a Moto G Stylus 2025: 21:9 widescreen, HD text, and the minimap of the top screen in the corner.*

![A Spirit Tracks cutscene at 21:9 on an Android phone: the scene fills the whole width, the game's letterbox bars only above and below](docs/images/phone-21x9-cutscene.jpg)

*Cutscenes in widescreen too: the scene fills the whole 21:9 width, with the game's own letterbox bars above and below.*

![A Tower of Spirits room on an Android phone: the DS's top and bottom screens shown joined as one tall widescreen picture](docs/images/phone-two-screen-joined.jpg)

*Rooms drawn across both screens (the Tower of Spirits) are shown joined, top above bottom, as one seamless picture.*

## Features

**Picture**
- Software, OpenGL and Compute renderers: 2x-8x on a PC, up to 4x on a phone
- Widescreen 16:10 (Steam Deck, tablets), 16:9 and 21:9: the 3D fills the screen, actors are drawn across the whole
  wide picture (no pop-in at the sides), cutscenes fill it too (the game's letterbox spans the width), and the HUD
  (hearts, timer, Menu button, the train's lever and horn cord) sits at the picture's edges and still answers touches
  there
- Two-screen 3D (the Tower of Spirits' rooms, where the game draws one tall view across both screens a frame at a
  time): both screens are shown joined, wide and without the gap between them, and back to the usual layout after
- HD text: dialogue, choices and labels drawn with a vector font at the screen's own resolution, kept with save states
  (from Phantom Hourglass Recomp, by chouette-cc)
- 3D textures (OpenGL renderer): the DS's pixels, smooth, sharp, or xBR (the texels' edges redrawn as smooth lines,
  like an emulator's xBRZ texture filter)
- Sharp or smooth filtering; the DS's shape or stretched

**Play**
- D-pad controls and an analog stick (on-screen or a gamepad's left stick: walk with a light push, run at the rim),
  **with no ROM patch needed**: the port does what d0k3's D-pad patch does in the game's code itself, so a build from
  your clean dump has them too
- Button actions (on by default, in the Buttons settings): where Link cannot move (the game's screens, a conversation
  and its choices, the map, the train), the D-pad or stick moves a pointer on the touch screen, A touches there (hold
  to drag) and B taps the back arrow, so the whole game plays on a controller. Holding L or R (an item out) brings
  the pointer on Link to aim it: A draws the boomerang's path, aims the bow, places a bomb. On the train B leaves the corner
  alone (it is Route there); on the Spirit Flute Left / Right (or the stick) slide the flute and L, R or X blows (R3 /
  N blow anywhere; X elsewhere is the spin attack, as Y + B). On the train, d0k3's QoL overdrive natively: 2nd gear and reverse 1.5 times faster, L
  or R held a boost (4 times), L + R in 2nd gear then either held 8 times
- **Controls** setting (Buttons): *Auto* (a controller in use brings the pointer and hides the phone's on-screen
  buttons; a touch brings them back), *Controller* (always: handhelds with built-in controls such as the AYN Thor or
  Odin), *Touch* (never). Xbox button layout by default (the button labelled A is the DS's A); Nintendo is a choice.
  Select + Start (either first) opens or closes the menu on PC and Android; L3 swaps the screen shown. With one screen
  shown, the touch screen comes up while the pointer is in use.
- Coming next: the train's gears on the triggers and a whistle button (the pointer works the lever and cord now),
  and A turning a message's page (the pointer's A does now)
- Plays the USA 1.0 release, not 1.1 (see [Which versions work](#which-versions-work)). Your clean dump, the
  D-pad patch or the D-pad + QoL patch: one build plays all three (built from whichever you have: the D-pad + QoL
  build when the patch is there; the QoL changes come only with the QoL ROM)
- 12 save-state slots with pictures, plus Continue from where you quit
- Language: Auto (the system's), English, French or Spanish, the three the USA ROM carries, plus German and Italian
  with a European ROM; in the PC menu, the phone's settings, `settings.ini` or `--language` (applies at the next start
  from the title screen, not Continue) (from Phantom Hourglass Recomp, by chouette-cc)
- **Europe (test):** a European dump (Revision 0 or 1) builds as it is (`--variant eur` when you also have a USA one). Its addresses come from the
  zeldaret/st decomp, not yet tried on a real European ROM: reports welcome. The D-pad controls and the analog
  stick are mapped for it too (untested).
- Touch, keyboard and gamepad; microphone and Spirit Flute blow buttons (no real microphone needed)

**Phone**
- A minimap of the other screen in the bottom-left corner (landscape), like a game's corner map: tap it to swap the
  screens, hold it to move it, pinch it to resize it, or hide it with the MAP button. It moves above dialogue boxes and
  hides in cutscenes.
- Movable on-screen controls, portrait mode with both screens like a DS held open
- Dual-screen handhelds (AYN Thor, Ayaneo Pocket DS, a dual-screen add-on) or a TV: one DS screen on each display
  (on by default when a second display exists; ≡ menu → Display or the start screen's Settings: *Dual screen*,
  *Second display shows*, *Touch screen* for the AYN Thor). Phones with one screen are unchanged. Not yet tried on such a device.
- 120 Hz (or 60 Hz) display mode and Android's performance hint, for a steady 60 fps

### PC and phone: what differs

The two builds share the game, the renderers and the menu, but each has a few things of its own. Most new features
are tried on a phone first, so the PC column can lag behind; this table is kept up to date with each release.

| Feature | PC (Windows) | Phone (Android) |
|---|---|---|
| Renderers | Software, OpenGL, Compute, 2x-8x | Software, OpenGL, Compute, up to 4x |
| Widescreen (16:10, 16:9, 21:9) | Yes (OpenGL / Compute) | Yes (OpenGL / Compute) |
| Two-screen 3D shown joined (Tower of Spirits) | Should work (same code); not tried on a PC yet | Yes |
| HD text, save states, Continue, language | Yes | Yes |
| D-pad controls and the analog stick | Keyboard arrows, a gamepad's D-pad or left stick | On-screen pad and stick, or a gamepad |
| Stylus | Mouse | Touch |
| Screens | One screen (Tab / F2 swaps), or both side by side (menu: Screen) | One screen, the other as a **minimap** in the corner; both in portrait |
| Second display (dual-screen handhelds, a TV) | No | One screen on each display (≡ → Display); untested on a device |
| Minimap | No (yet) | Yes: tap to swap, hold to move, pinch to resize, MAP hides it |
| Microphone / blow, lid | Hold M / C | MIC, BLOW and LID buttons |
| Movable on-screen controls | No (not needed) | Yes ("Move and resize controls") |
| Fullscreen, screenshot, fast-forward | F11, F12, hold \` | No (always fullscreen) |
| 120 Hz mode, Android performance hint | No (follows the monitor) | Yes |

Tested devices, measurements and known issues: [TESTING.md](TESTING.md).

Ideas and features being considered next: [docs/WISHLIST.md](docs/WISHLIST.md).

## What you need

- Your own dump of the game. Which release you have matters: the program knows a dump by its SHA-1, whatever the
  file is called.

  ### Which versions work

  | Release (No-Intro name) | SHA-1 | Plays? | D-pad and analog stick |
  |---|---|---|---|
  | **USA 1.0** — *Legend of Zelda, The - Spirit Tracks (USA, Australia) (En,Fr,Es)* | `1f0921b5e99db9d92d24710f1b004e4f3c997b73` | **Yes** (the main target) | **Yes, native**, no patch needed (tested on a phone) |
  | USA 1.0 with d0k3's D-pad patch v0.9c | `6a63d88702c34da626e273dfca4931d52ac4551b` | Yes | Yes (the patch's own code) |
  | USA 1.0 with d0k3's D-pad + QoL patch v0.9c | `6896c1db2b3a725cb991f711a875fc2228b7620e` | Yes (built by default when this dump or the patch is there) | Yes, plus the patch's QoL changes |
  | **USA 1.1** — *Legend of Zelda, The - Spirit Tracks (USA) (En,Fr,Es) (Rev 1)* | `9953bce6ce32c35d084300c32b555b40aa013047` | **No, not supported** | — |
  | Europe Rev 0 — *Legend of Zelda, The - Spirit Tracks (Europe) (En,Fr,De,Es,It)* | `9e99cc803a14ce038eb908db585431f8254f09ee` | Test (`--variant eur`), untried | Mapped, untested |
  | Europe Rev 0 (PT-BR) — *Legend of Zelda, The - Spirit Tracks (Europe) (PT-BR)* | `25754d08acf6d38b1faf79d2817a798e740dacd1` | Yes (`--variant eur`) | Mapped |
  | Europe Rev 0 (D-pad patch PT-BR) — *Legend of Zelda, The - Spirit Tracks (Europe) (D-pad patch PT-BR)* | `573c95f60bc0a1e6d00076066dbf84cbd2cf52c5` | Yes (`--variant eur`) | Mapped |
  | Europe Rev 1 — *… (Europe) (En,Fr,De,Es,It) (Rev 1)* | `dcb221a89acb894503a461c2c7d4cfdad9a06b68`, `b9096f46e9163750a9e3f6c2fc0758e6094b6135`, `b0288a880498c12508e53f4373085eb88955e14b`, `4efbff9a263fe622f3f7e7cfb7bea8046b86e57d` or `52d7f22255d5d86fc40d3a43c7de969e0365ff7d` | Test (`--variant eur`), untried | Mapped, untested |

  - **Get the USA 1.0 release.** USA 1.1 (Rev 1) is a rebuild of the game: nearly all of its code moved, so the port
    can't use it at all yet. If your dump's SHA-1 isn't in this table, it won't build.
  - To see your dump's SHA-1 on Windows: `Get-FileHash -Algorithm SHA1 your-dump.nds` in PowerShell.
  - Dump your own cartridge (for example with a DS homebrew dumper such as GodMode9i). No-Intro's names above are what
    a dump usually gets called; the box doesn't say which revision a cartridge is, so check the SHA-1.
  - A European dump builds as it is, with no option (`--variant eur` picks it when you have a USA one too). Its addresses come
    from the zeldaret/st decomp and haven't been tried on a real European ROM yet: reports welcome. An APK plays the
    revision it was built from.

- Optional: d0k3's *DPAD & QoL Hack v0.9c* (the folder `loz_st_dpad_qol-v0.9c` with its BPS files), for its QoL
  changes (L / R blow the Spirit Flute and speed up the train, and more). It applies to USA 1.0 only. The D-pad
  controls and the analog stick no longer need it: a build from your clean dump has them, and the build uses the patch by itself when it finds it.

- Windows 10/11 64-bit, about 10 GB of disk, and an OpenGL 3.3 GPU for the GPU renderers.
- For Android: an Android 8+ arm64 phone (OpenGL ES 3.2 for the GPU renderers) and a USB cable.

## Download and play (easiest)

No tools to install: the program builds the game from your ROM on your own PC or phone, once, in about a minute (longer
on slow machines). Nothing from the game is downloaded or included. You need your own USA dump (clean, D-pad patch or
D-pad + QoL patch v0.9c; see [What you need](#what-you-need)).

**Windows 10/11 (64-bit):**
1. Download `SpiritTracks.exe` from the [latest release](../../releases/latest).
2. Run it. The browser and Windows SmartScreen may warn that the file is unrecognised (it is not code-signed yet):
   choose *Keep*, then *More info → Run anyway*.
3. Select your ROM when it asks. It builds the game, then starts it. A newer `SpiritTracks.exe` rebuilds the game
   by itself the first time it starts, saves kept.

**Android 8+ (arm64):**
1. Download `SpiritTracks.apk` from the [latest release](../../releases/latest) on the phone and open it (allow your
   browser to install apps when Android asks; Play Protect may warn about an unknown app: *Install anyway*).
2. Tap *Choose game ROM*, pick your dump, and let it build.
3. Updates: when a new release is out, the start screen shows *Update to vX*; it downloads the new APK and Android asks
   you to confirm. Your saves stay, and the game is built again for the new version. The check (GitHub's release list,
   at most every 6 hours, nothing about you is sent) can be turned off in Settings.

`SHA256SUMS.txt` in each release has the files' checksums. The version and commit are shown on the start screen
(Android) and in the window title and menu (Windows).

## The launcher, changing the ROM, starting over (Windows)

After the first build, `SpiritTracks.exe` opens a launcher before the game. The game page has **CONTINUE** (where you last quit) or
**PLAY**, and **Start game** (from the title screen). The cog opens Settings, which has two tabs. **Display** holds the
main settings: screen, renderer, resolution, 3D textures, widescreen, fullscreen and HD text. The in-game menu (F1 or
Esc) has the rest. **Game files** has **Change ROM...** (pick another dump: the game is built again from it, saves
kept), **Rebuild game** (from the kept ROM) and **Open folder** (the data folder). The X quits. Mouse, keyboard
(arrows, Enter, Esc) and gamepad (D-pad, A, B, shoulder buttons) all work. `--no-launcher` starts the game straight away; `--setup` builds again from the command line.

Everything lives in the data folder (the launcher's Settings, **Game files**, **Open folder** opens it):

- `%APPDATA%\ST-Recomp\SpiritTracks` (paste it into Explorer's address bar), or
- `data\` next to the exe when a file named `portable.txt` is next to it (a portable copy, e.g. on a USB stick).

| Folder / file | What it is | Starting over |
|---|---|---|
| `game\` | the game built from your ROM (`st_game.dll`, `st_game.id`) | delete: it is built again at the next start |
| `rom\` | the copy of your ROM it was built from (`bkie.nds`) | delete to be asked for a ROM again |
| `saves\` | your in-game save (`bkie.sav`) | **keep** |
| `states\` | save states and the Continue state | keep (delete only to drop them) |
| `settings.ini` | settings | delete to go back to the defaults |

To start over with a different ROM by hand: close the game, delete `game\` and `rom\`, start `SpiritTracks.exe` and select
the new dump. Your saves stay.

Save states and the in-game save: a save state holds the game's save as it was when the state was made, so loading a state (or Continue) brings that save back with it. Your save file changes only when you save in the game after loading, and the file from before is kept as `saves\bkie.sav.bak-before-state`.

**Replacing the save file by hand** (copying another `bkie.sav` into `saves\`): close the game first, then also move the Continue state out of `states\` (`resume.state` and the files next to it), or Continue will bring the old save back. Start the game with **START GAME** and load your file from the title screen. (On Android, the launcher's Save file import does this for you.)

## Quick start: build it yourself

You build the game from your own copy of the game, on Windows or Linux. It takes about an hour the first time, mostly
waiting. Step by step (Windows; on Linux, the same commands with `python3`):

1. **Install Git and Python** (to download this project and run its build script): open the Start menu, type
   `PowerShell`, open it, and paste this line (right-click pastes), then press Enter:
   ```powershell
   winget install --id Git.Git -e; winget install --id Python.Python.3.12 -e
   ```
   Close PowerShell and open it again afterwards.
2. **Make a folder for everything**, for example `C:\Games\st-workspace`, and inside it a folder named `roms`. Put
   your Spirit Tracks dump (USA 1.0) in `roms` (any file name).
3. **Optional, for the QoL patch's extras:** put d0k3's patch folder `loz_st_dpad_qol-v0.9c` in `roms\patches\`.
   Without it, nothing changes in the steps below: the build uses your dump as it is, and the D-pad controls, the
   analog stick and the train's boost work all the same.
4. **Download the project** into that folder. In PowerShell, paste these two lines (change the path if you used another
   folder):
   ```powershell
   cd C:\Games\st-workspace
   git clone --recurse-submodules https://github.com/dguillot-gh/phantom-tracks.git st-recomp
   ```
   Don't use GitHub's green "Download ZIP" button: the ZIP leaves out melonDS, and the build then fails.
   The folder should now look like this:
   ```
   C:\Games\st-workspace\
     st-recomp\                              (the project)
     roms\your-dump.nds                      (your game)
     roms\patches\loz_st_dpad_qol-v0.9c\     (the patch, if you have it)
   ```
5. **Build it.** The first command checks for the build tools and installs the missing ones (Windows asks for admin
   once); the second builds the game and makes its folder:
   ```powershell
   cd st-recomp
   py -3.12 scripts\build.py setup --install --yes
   py -3.12 scripts\build.py build --tests
   py -3.12 scripts\build.py package
   ```
   Then open `C:\Games\st-workspace\games\SpiritTracks\` and double-click
   `SpiritTracks.exe` (`PLAY.cmd` does the same). That folder is the whole game: move it anywhere you like.
6. **For an Android phone:**
   - Turn on USB debugging once: Settings → About phone → tap **Build number** seven times; then Settings → System →
     Developer options → **USB debugging** on.
   - Plug the phone into the PC with a USB cable and tap **Allow** on the phone when it asks.
   - In the same PowerShell window:
     ```powershell
     py -3.12 scripts\build.py android setup --install
     py -3.12 scripts\build.py android build
     py -3.12 scripts\build.py android install
     ```
     It builds the app, installs it and copies your game in. Without a cable, skip `android install`: the app is in
     `apks\`; copy that file to the phone, tap it to install, and pick your ROM on the app's start screen.

**If something goes wrong:** the build stops with a line that says what's missing. Every step's full output is in the
workspace's `logs\` folder; attach the newest log when you [open an issue](../../issues). Don't attach your ROM or the
patch.

## Building

The short version, for people who already use Git and Python 3.12+ (with CMake 3.28+, Ninja and a C/C++ toolchain;
`scripts/build.py setup` checks them). Put the repository, your ROM and the patch side by side:

```
workspace/
  st-recomp/                           (this repository)
  roms/your-dump.nds                   (any name)
  roms/patches/loz_st_dpad_qol-v0.9c/  (the patch)
```

```text
git clone --recurse-submodules <this repository> st-recomp
python3 st-recomp/scripts/build.py doctor
python3 st-recomp/scripts/build.py build --tests
python3 st-recomp/scripts/build.py package
python3 st-recomp/scripts/build.py play
```

This builds the best version your files allow (patching your dump when the patch is there; your dump as it is
otherwise), and makes a `games/SpiritTracks/` folder. For the
phone: `android build`, then `android install` over USB with your ROM. Every command takes `--dry-run` and
`--variant qol|dpad|clean|eur` (to pick one build, in its own folder). The complete guide (setup, packaging, ROM selection, Android, tests):
[scripts/README.md](scripts/README.md).

## Controls

**PC:** the mouse is the stylus. Arrows = D-pad, X/Z/S/A = A/B/X/Y, Q/W = L/R, Enter/Right Shift = Start/Select.
M (hold) = blow into the microphone, C (hold) = close the lid. F1 or Esc opens the menu. F5/F8 save/load a state.
Tab/F2 switch screens, F3 sharp/smooth, F4 FPS counter, F11 fullscreen, F12 screenshot, \` (hold) fast-forward.
Gamepads work too (the menu can make the left stick an analog stick).

**Gamepad (PC):** Start taps the game's Menu button (on the touch screen), Select + Start opens the menu (on Android too, which a controller then drives the same way), L3 swaps the screen shown, R3 blows into the microphone. In the menu: D-pad, A to choose, B to close, L / R for the settings' categories (Display, Graphics, Game, Dev), Select for the next page.

**Android:** touch is the stylus. The small buttons are the menu (≡), TOP (the top screen), ⟳ (portrait), MAP (the
minimap), MIC, BLOW and LID. The menu has the renderer, widescreen, HD text, save states, the analog stick and
"Move and resize controls".

The D-pad (or the stick) moves Link, Y + D-pad walks, B slashes (with a direction: the other slash), Y + B or X spins,
A talks to, picks up or hits the nearest person or thing in front of Link (else taps just in front of him), A with
a direction rolls. The game's own button shortcuts move to Select: Select + Right
the menu bar, Select + Down the map, Select + Left switches Link and Zelda, Select alone or Select + Up the
Collection (with Button actions the game sees the face buttons and the D-pad only that way, as in the Phantom
Hourglass port). These work on every ROM (native since 2026-11-25; on the patched ROMs the patch's own code does
it). With the QoL patch L or R also blow the Spirit Flute and speed up the train (the patch's own readme has the full
list).

## Testing and reporting issues

Known issues and the devices it's been tested on are in [TESTING.md](TESTING.md).

What is planned, being worked on and in testing, for both this game and its sister project, is on the public
[project board](https://github.com/users/dguillot-gh/projects/3) (filter it by game or area).

Found a bug? The quickest way is **Report a bug**: in the PC launcher's settings (Game files) or the in-game menu
(F1 / Esc), on the phone in the launcher or the game's ≡ menu. It writes one text file with the app version, the ROM's
release and SHA-1 (never the ROM itself), your system and GPU, your settings, the game build's logs and the end of the
program's log.

- **PC:** the file (`bug-report-<date>.txt`) is saved in the data folder (`%APPDATA%\ST-Recomp\SpiritTracks`, or `data\` beside the
  program with `portable.txt`), the folder opens, and so does a GitHub "new issue" page with a short summary filled in:
  describe what happened and drag the file into it. The program's own log is `log.txt` in the same folder.
- **Phone:** the share sheet opens with the file attached: send it by email, Discord, Drive, or post it on GitHub.

**Slowdowns or stutter?** Every report includes the frame timing of the last two minutes of play (`perf.txt`: one
line a second with the frame rate and where each frame's time went). For more detail, turn on the **Performance log**
first: on the PC in the launcher's settings (*Performance log (developer)*), on the phone in the launcher's Settings,
*Developer options*. Then play the slow part, and send a report: the log then has every slow frame as well.

Or [open an issue](../../issues) yourself and include:

- **Where:** PC or phone, with the phone model
- **Settings:** renderer (Software, OpenGL or Compute), resolution, widescreen, HD text on or off
- **ROM:** clean, D-pad or D-pad + QoL
- **What happened:** the steps to get there, plus a screenshot or a save state if you can
- **Logs:** build problems: the log in the workspace's `logs\spirit-tracks\` folder. Game problems on Android:
  `adb logcat` output (tag `strecomp`).

Please don't attach your ROM or any game files.

## How it works

`ntr-recomp` turns the ROM's functions into C (boundaries from the zeldaret decompilation), which compiles into a game
module that `ntr-runtime` runs natively, with melonDS providing the rest of the DS hardware. The game's threads run on
host fibers, and its anti-piracy checks (DS Protect) are answered as a genuine cartridge would. Porting notes:
[ST-PORT.md](ST-PORT.md).

| Folder | What |
|---|---|
| `frontend/` | the program (PC and Android), the menu, save states, HD text, Spirit Tracks's hooks, `config/bkie` |
| `android/` | the Android app: launcher, on-screen pad, minimap, menu |
| `recompiler/` | `ntr-recomp`: ARM/Thumb decoder, function discovery, C emitter |
| `runtime/` | `ntr-runtime`: the DS around the recompiled code (melonDS), threads, save states |
| `common/` | ROM reading, SHA-1, the supported dumps |
| `third_party/` | melonDS (submodule) and its build glue (widescreen, HUD), stb_truetype; SDL3 is fetched at build time |
| `scripts/` | the build scripts |
| `tools/` | the BPS patcher, the copyright guard, the OpenGL ES shader check, the icon, the function list importer |

## Credits and licence

Recompiler and runtime from [FFCCEOT-Recomp](https://github.com/JonathanDC64/FFCCEOT-Recomp) by JonathanDC64; DS
hardware from [melonDS](https://github.com/melonDS-emu/melonDS); function boundaries from the
[zeldaret/st](https://github.com/zeldaret/st) decompilation; HD text, the language selector and the European ROM support from
[chouette-cc](https://github.com/chouette-cc)'s work on Phantom Hourglass Recomp; the Inter font by Rasmus Andersson.
The D-pad and QoL patches are by d0k3 and Greiga Master / StraDaMa (not included). Details in [NOTICE.md](NOTICE.md).

GPL-3.0 ([LICENSE](LICENSE)). *The Legend of Zelda: Spirit Tracks* is © Nintendo; this project is not affiliated with
or endorsed by Nintendo.
