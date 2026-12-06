# Engine integration plan (Phase 0)

The plan for the "Engine integration" epic on the [project board](https://github.com/users/dguillot-gh/projects/3):
Phantom Hourglass (PH, this repository) and Spirit Tracks (ST, `dguillot-gh/spirit-tracks-recomp`) share one engine
instead of two hand-synced copies, and three outside contributions land on it:

- PH PR #47 (CyrosX): CMake presets + a Python build CLI in place of the PowerShell scripts.
- ST PR #56 (jeremie84tr): Europe ROM speed, smooth 3D (60 fps / Free), smooth camera cuts, cinema bars and depth of
  field, free camera, macOS, train controls, fan voice acting, microphone, cutscene launcher.
- PH issue #39 (Vizpok, fork `Vizpok/phantom-hourglass-recomp` branch `pc-improvements`): better 60 fps pairing,
  widescreen fixes, HD text on Europe, and a PC interface (dynamic screens, frames, showcase, controls page, pause,
  autosaves, Spanish).

Then the graphics requests: ST #25 (texture filters), ST #26 (frame interpolation above 60), ST #27 (Lossless Scaling).

Phase 0 is audit and plan only. Nothing here is merged or changed in the engine. Measured against `origin/main` of both
repositories on 2026-12-02 (PH `5861a03`, ST `8a09e5b`).

Rules that hold for every phase: one branch per item; a shared feature lands in both games in the same round; PC and
Android stay at parity (a PC-only feature ships with its Android switch, or waits); CI builds (no heavy local builds);
each step leaves both games building and playable.

---

## 1. Audit: what PH and ST share today

How it was measured: every file of both trees compared after mapping the game names (`ph_`/`st_` file prefixes,
`ph::`/`st::`, `PH_`/`ST_`, `com.phrecomp.ph`/`com.strecomp.st`, `PhInput`/`StInput`, the game titles). "Rename-only"
means the files are the same once those names are mapped.

### 1.1 Summary by area

| Area | Identical | Rename-only | Drifted | PH-only | ST-only | Verdict |
|---|---:|---:|---:|---:|---:|---|
| `runtime/` | 17 | 0 | 4 | 0 | 0 | **Engine.** Small, two-way drift (below) |
| `recompiler/` | 1 | 0 | 6 | 0 | 0 | **Engine.** ST is ahead (ABI 3) |
| `common/` | 5 | 0 | 2 | 0 | 0 | **Engine**, except the ROM table (game data) |
| `third_party/` (ffcc patches, shaders) | 71 | 0 | 2 | 0 | 0 | **Engine.** `CMakeLists.txt` holds game patches inline |
| `frontend/src` | 4 | 20 | 25 | 6 | 1 | Mostly engine; hooks/text/stick/actions are game code |
| `frontend/config/<code>` | 0 | 0 | 0 | 6 | 9 | **Game** (decomp configs per release) |
| `android/` Java | 0 | 0 | 14 pairs | 1 | 1 | Engine with per-game menus; package names differ |
| `android/` gradle, res | 7 | 2 | 9 | 2 | 0 | Game identity (applicationId, icons, art) |
| `scripts/` | 0 | 0 | 11 | 6 | 1 | Same scripts, names and ROM variants differ |
| `tools/` | 10 | 0 | 8 | 0 | 1 | Engine tools; `bps_patch.py` ST-only |
| `tests/` | 4 | 1 | 3 | 1 | 0 | Engine tests + game tests |
| `.github/workflows/build.yml` | | | 1 | | | Drifted: PH has the Linux AppImage job and CI unit tests |
| `CMakePresets.json` | | | 1 | | | PH: `macos-release`; ST: `release-dpad/clean/eur` |

### 1.2 File by file (the parts that matter)

**runtime/** (engine; 17 of 21 files identical)

| File | State | Detail |
|---|---|---|
| `src/fiber.cpp` | drifted, PH ahead | PH has the macOS Apple Silicon context switch (Mach-O names); ST only Android arm64 |
| `src/runtime.cpp` | drifted, ST ahead | ST picks `wide_layer` from `FfccDrawnScreenSwap` (the swap as the frame was drawn; ST's two-screen 3D) |
| `include/ntr/recomp.h` | drifted, both ways | ST: `NTR_ABI_VERSION 3`, `NTR_MAX_PROBES 8`, `rom_sha1`. PH: ABI 2, 4 probes, `game_code` |
| `include/ntr/runtime.hpp` | drifted, PH ahead | PH: `GameCode::game_code` |
| `gx_match/gx_stream/gl_between/gx_hook`, `melon_platform`, `nitro`, `savestate`, `swi`, mic sample | identical | the interpolation base is the same in both today: good starting point |

**recompiler/** (engine; ST ahead): ST adds the `addpl` jump-table form (`decode.cpp`, found at ST 0x0206c9d8),
deferred `before`/`instead` hooks for functions discovery finds late (`analysis.cpp`), 8 overlay probes and the ROM's
SHA-1 in the module (`emit.cpp`, `program.cpp`). PH keeps `game_code` in the module. The union is needed: ABI 4 =
ST's ABI 3 + PH's `game_code`.

**common/**: `rom.hpp` drifted (ST adds `size`, `revision` and a CRC-32/size fallback, `find_known_rom`, for patched
dumps and EU rev 1). `known_roms.cpp` is game data (the table of dumps).

**third_party/CMakeLists.txt** (the melonDS patches, `ffcc_patch(...)` string replacements):

| Patch | PH | ST | Verdict |
|---|---|---|---|
| `MELONDS_DIR` cache path (Nix, out-of-tree) | yes | no | engine, take PH's |
| full-screen viewport follows the scene each frame (`FfccWideExtra`) | no | yes | engine (harmless for PH: only a 256-wide viewport set once) |
| joined screens: projection shift 8192 (`ffcc_join_screens`) | no (flag absent) | yes | engine with a game flag (off unless the frontend sets it) |
| `FfccDrawnScreenSwap` (screen swap at line 191) | no | yes | engine |
| letterbox window spans the wide picture | no | yes | engine (Vizpok fixed the same for PH: pause veil, cutscene bars, door circle) |
| HUD side clusters: PH's bottom bar to the left, ST's horn cord and bar to the right | `ph_bar` | `ph_bar` + `st_hanging` | **game parameter**: today both live in one string patch; split into a `FfccHudSidesProfile` value set by the game |
| HUD seen: the hearts row counts | yes | no (32-wide sprites only) | game parameter |
| `PH_GLES_SHADERS` / `ST_GLES_SHADERS` option | name only | | rename to `ENGINE_GLES_SHADERS` |

**frontend/src**

| Kind | Files |
|---|---|
| Rename-only (engine as is) | `android_build`, `bug_report.hpp`, `button_map`, `embedded_toolchain`, `gles_compat`, `log_file`, `pc_launcher`, `pc_optimizer.cpp`, `perf_hint`, `perf_log`, `png`, `second_display.hpp`, `win_pick` |
| Drifted, engine | `main.cpp` (2446/2468 lines, ~570 differ), `menu.cpp/.hpp` (PH: achievements page, mouse wheel; ST: `wide_mode` 16:10), `gl_present` (ST: `hold_wide` for two-screen 3D, "cinema subtitles" wording), `layout.hpp` (ST: `wide_layer` 2 = both screens joined), `game_module` (ST: `rom_sha1` check), `pad_input.hpp`, `second_display.cpp`, `game_builder`, `android_bridge.cpp` (JNI names), `bug_report.cpp`, `frontend/CMakeLists.txt` |
| Game, same interface | `*_hooks`, `*_actions`, `*_stick`, `*_text` (addresses, game objects, HD text hooks). ST's `Addresses` struct is the better shape |
| PH-only | `achievements.*` (67 achievements), `ph_pad_hooks.*`, `ph_temple.*` (Temple of the Ocean King), configs `azee`, `azep` |
| ST-only | `st_pad.cpp` (native D-pad controls), configs `bkie`, `bkip`, `bkip1` |

**android/** (Java, per package `com.phrecomp.ph` / `com.strecomp.st`; lines that differ after name mapping):
`DualDisplay`, `FpsBadge`, `PadMap` 0; `OptimizeService` 2; `UpdateCheck` 6; `BugReport`, `GameOptimizer` 8;
`DsPad`, `GameBuilder` 12; `LauncherLook` 13; `PhInput`/`StInput` 16; `GameActivity` 30; `PhMenu`/`StMenu` 41;
`LauncherActivity` 109. Game-only: `PhAchievementsUi` (PH), `LauncherArt` (ST). Native calls are bound by name
(`Java_com_phrecomp_ph_PhInput_nativeSetButtons` ...), so a shared Java library needs one package or `RegisterNatives`.

**Names that differ only per game** (the game-specific interface must provide them): namespaces `ph::`/`st::`;
packages `com.phrecomp.ph`/`com.strecomp.st`; Java classes `PhInput`/`PhMenu`/`StInput`/`StMenu`; CMake project
`PHRecomp 0.1.0`/`STRecomp 0.2.0`; targets `PhantomHourglass`/`SpiritTracks`; options `PH_ROM`/`ST_ROM`,
`PH_SHELL`/`ST_SHELL`, `PH_GLES_SHADERS`/`ST_GLES_SHADERS`; macros `PH_BUILD_LABEL`/`ST_BUILD_LABEL`; env vars
`PH_*`/`ST_*` (`ST_PAD_DEBUG`, ...); `scripts/game.json` (also read by NDS Manager); `ph-common.ps1`/`st-common.ps1`.

**Conclusion of the audit:** the engine is already one codebase in two copies. About 80% of `runtime/`, `third_party/`
and `common/` is byte-identical, and most of the frontend differs by names only. The drift is recent and two-way (PH:
macOS, Nix, achievements, Linux CI; ST: ABI 3 recompiler, two-screen 3D, patched-ROM detection). Consolidating is a
move plus a reconciliation of ~15 drifted files, not a rewrite.

---

## 2. The three contributions, split into reviewable pieces

### 2.1 PH PR #47 (CyrosX): build system

70 files, +2462 / -1747, 6 commits, base `ac7047c` (48 commits behind PH `main`). `git merge-tree` shows one textual
conflict (`tests/CMakeLists.txt`); `build.yml`, `frontend/CMakeLists.txt`, `main.cpp`, `third_party/CMakeLists.txt`
auto-merge but need a look.

| Piece | Files | Size |
|---|---|---|
| A. CMake metadata and install: `cmake/GameMetadata.cmake`, `BuildMetadata.cmake`, `InstallGame.cmake`, `ValidateLocalGame.cmake.in`, `WriteArtifactStamp.cmake`; SDL version from metadata | cmake/, CMakeLists, third_party | M |
| B. Python CLI `scripts/ph.py` + `scripts/phbuild/` (setup, desktop, android, device, roms, smoke, ci) and its 48 tests | scripts/ | L |
| C. Removal of the PowerShell scripts (`1-INSTALL-TOOLS.ps1` ... `RUN-ANDROID.ps1`, `ph-common.ps1`, `ci-build.ps1`) and the `.sh` builders | scripts/ | M (deletes) |
| D. CI: `build-tools.yml`, `build.yml` calling the CLI; ROM-free Windows/Linux/macOS matrix | .github | S |
| E. Android: `build.gradle` reads `ndkVersion` from `scripts/game.json`; comment updates | android/ | S |
| F. Docs: README, `PH-PORT.md`, `HANDOVER.md`, `BUILD_BASELINE.md`; Ruff fixes in `tools/*.py` | docs, tools | S |

Risks:
- **Behaviour change for users**: the PowerShell entry points (the README's "1-2-3" path on Windows) are removed;
  Windows users now need Python 3.12+. Keep thin `.ps1` wrappers that call `python scripts/ph.py` for one release.
- **Untested platform**: "Actual Windows game builds remain untested" (author on macOS). Windows is the main platform.
  CI matrix "configured; hosted runs have not yet been executed". OpenGL ES and Compute not tested.
- **NDS Manager**: retired (the maintainer, 2026-12-03: it no longer matters); `scripts/game.json` is the build's
  metadata, read by CMake and the CLI only.
- **PH-only**: `scripts/ph.py`, `phbuild/` hard-code PH. With a shared engine this becomes the engine's build CLI with a
  game manifest; worth asking CyrosX to generalise now (one `game.json` per game) rather than port it twice.
- `main` gained the Linux AppImage job and CI unit tests since the base: the CI rewrite must keep them.

### 2.2 ST PR #56 (jeremie84tr)

49 files, +5717 / -206, 35 commits (with merges), base `1056881` (17 behind ST `main`). Textual conflicts:
`frontend/CMakeLists.txt`, `frontend/src/gl_present.hpp`, `frontend/src/main.cpp`, `runtime/src/melon_platform.cpp`.
Almost all of it is engine code (`runtime/`, `third_party/`, `frontend/main.cpp`, `menu.cpp`), so with the current layout
every piece would have to be copied into PH by hand: this is the strongest reason to do Phase 2 before Phase 3.

| # | Piece | Main files | Engine/game | Size |
|---|---|---|---|---|
| 56a | Europe speed: `vblank_wake_lead` (ARM7 runs two lines before a VBlank wakes the halted ARM9) + EU dump with decrypted secure area | `runtime.cpp`, `runtime_internal.hpp`, `known_roms.cpp`, `game.json`, `st-common.ps1` | engine + ST data | S |
| 56b | macOS: arm64 Mach-O fibers, Intel x86-64 context switch, dylib link | `fiber.cpp`, `frontend/CMakeLists.txt` | engine (PH already has the arm64 half) | S |
| 56c | Microphone: blow = synthetic square wave the game's breath detector accepts; sample input = recording; `ST_MIC_DEBUG` | `melon_platform.cpp`, `pad_input.hpp`, `main.cpp` | engine | S |
| 56d | Smooth 3D v2: object pairing by hash/shape/place, camera blended as a turn, billboards, sprites at 60, Free mode on its own clock (`display_fps`), VSync, pacing | `gx_match` (+1216), `gx_stream` (+457), `gl_between`, `runtime.cpp`, `main.cpp`, `menu.cpp`, `tests/test_gx*.cpp`, `tools/*_report.py` | engine | XL |
| 56e | Smooth camera cuts (`same_place`, `camera_look_between`), `ST_FAKE_CUT` | `gx_match`, `gx_stream`, `runtime.cpp` | engine, needs 56d | M |
| 56f | Cinema bars and depth of field (`FfccPost3DHook`, `gl_cinema.cpp` +414) | `gl_cinema.*`, `third_party/CMakeLists.txt`, menu | engine | L |
| 56g | Two-screen 3D on one screen; title screen steady | `gx_stream`, `layout.hpp`, `gl_present` | engine + ST | M |
| 56h | Free camera (`Runtime::set_view_offset`, numpad) | `runtime.hpp`, `main.cpp` | engine (PC-only input) | S |
| 56i | Warp (stable UV) fixes, widescreen HUD tweaks | `ffcc_stable_uv.inc`, `third_party/CMakeLists.txt` | engine (+ ST HUD parameter) | M |
| 56j | Train gamepad controls (lever, whistle, right stick view), Android switch | `st_train.hpp`, `st_hooks.cpp`, `st_pad.cpp`, `StMenu/StInput/GameActivity` | ST game | S |
| 56k | Fan voice acting (`st_voice`, `tools/voice_pack.py`) | `st_voice.*`, `st_text.cpp`, `main.cpp` | engine mixer + ST matcher | M |
| 56l | Cutscene launcher (`ST_CUTSCENE`, debug) | `st_cutscene.cpp` | ST game, debug | S |
| 56m | PC: silent while unfocused; debug tools (`--gx-probe`, `--gx-dump`, traces, `winshot`) | `main.cpp`, `tools/` | engine | S |

Risks:
- **Defaults that change behaviour** (the PR says "every option is off or as before ... except where noted"):
  `smooth_cuts = true`, `cinema_bars = 1` (cutscenes), `cinema_dof = 1` (cutscenes) are on by default; PC mute while
  unfocused is always on (some players run it in a window beside other apps: make it a setting). Proposal: cuts, bars
  and DOF default Off until play-tested on both games and on a phone; opt-in.
- `vblank_wake_lead` runs for every game and ROM (not EU-only): changes timing for ST USA and for PH. Needs a PH and ST
  USA regression (frame pacing, `--perf-log`, a long play script) before it lands.
- The microphone rewrite replaces the white noise for every game: PH's blowing (candles, dust, the Wind Temple) must be
  re-tested.
- **Europe-only addresses**: train controls and the cutscene launcher have Europe rev 0 addresses only (`0x020AF780`,
  `0x02071000`, `0x027E09A4`, the lever states `0x02138F..`); gate them on the release and add USA / EU1 later through
  the `Addresses` table, or hide the option elsewhere.
- **Untested platforms**: Android builds of the branch, the USA ROM and EU rev 1. DOF is OpenGL-only (not GLES, not
  Compute): the Android menu must hide it. Free mode and VSync on Android (Swappy, Phase 5) are not covered.
- **PC-only features needing an Android switch**: interp Free / display fps, smooth cuts, bars, DOF, VSync, voice
  acting (pack in the data folder), mute-unfocused (Android: on pause already). Only train controls has its Android
  switch in the PR.
- **Overlap with Vizpok**: 56d and Vizpok's 60 fps pairing both rewrite `gx_match.cpp` from the same base. Pick one
  base (see 2.4).
- Voice acting: the PR keeps ROM text and recordings out of the repository (data folder only). Keep that rule;
  `tools/voice_pack.py` uses faster-whisper (optional dev tool, not a runtime dependency).
- Size: +1216 lines in one matcher. Needs its unit tests (`test_gx`, `test_gx_jitter`) in CI on both games.

### 2.3 PH issue #39 (Vizpok): PC UI fork

Fork `Vizpok/phantom-hourglass-recomp`, branch `pc-improvements` (`cc3bfcd`), from `8b85adf` (before v0.3.0): 9 commits
ahead, 95 behind PH `main`, 77 files, +13300 / -581. No PR yet: the issue asks for one PR per area. Read through the
GitHub API only; nothing was downloaded or run from the issue's comments.

| # | Piece | Main files | Engine/PH/PC | Size |
|---|---|---|---|---|
| 39a | 60 fps pairing v2: objects paired by place, camera loads/copies kept whole, skinned models, texture-matrix wrap, 20 Hz scenes, `Dual3D` | `gx_match` (+711), `gx_stream`, `dual_3d.hpp`, `tests/test_gx.cpp` (+816), `tests/gx_pairs.cpp` | engine | L |
| 39b | Widescreen: 4:3 projection squeezed in the geometry engine (touches, culling, 2D agree); pause veil, cutscene bars, door circle span the width; `ph_camera_planes/test` | `third_party/CMakeLists.txt`, `ph_hooks.cpp` | engine + PH hooks | M |
| 39c | Europe hooks (AZEP camera, 7 HD text hooks), `kOamMgrEurope`, evenly spaced HD letters (`hd_layout.hpp`) | `config/azep/hooks.txt`, `ph_text.cpp`, `hd_layout.hpp`, `tests/test_layout.cpp` | PH game | S |
| 39d | Dynamic screens: layout follows the scene (`settle_auto_view`, `views_for`), right click swaps | `runtime.cpp` (frame signals), `layout.hpp`, `main.cpp` | engine (+ Android) | M |
| 39e | Mouse edge (`Stylus`), stick and stylus take turns (`TouchTurns`) | `stylus.hpp`, `touch_turns.hpp`, tests | engine, PC | S |
| 39f | VSync on, `SoundFade`, atomic file writes | `gl_present`, `sound_fade.hpp`, `file_write.hpp` | engine | S |
| 39g | Game pause on Esc; autosaves every 5 min, off-thread (`on_state_taken`) | `game_pause.hpp`, `autosave.hpp`, `runtime.hpp`, `savestate.cpp` | engine | M |
| 39h | Controls page (keyboard, mouse, gamepad; three views) | `controls.*`, `controls_page.*` (+1299), `test_controls.cpp` | engine, PC | L |
| 39i | Frames round the screens, drawn console shader (+1465) | `console_shader.hpp`, `frame_colors.hpp`, `layout.hpp` | engine, PC | L |
| 39j | Showcase with progress from ROM and save; hourglass sand | `rom_sprites.*`, `sand_glass.hpp`, `main.cpp` | PH game, PC | M |
| 39k | Spanish menus + 67 achievements | `tr.hpp`, `achievements_es.hpp`, `font8x8_ext_latin.h` | engine i18n + PH strings | M |
| 39l | Icon of its own (`tools/hourglass`) | `app.ico`, tools | PH | S, optional |

Risks:
- **Performance** (measured by the maintainer on 2026-11-30): median fine, but 1% lows 59.7 -> 58.0 (GPU) and
  59.8 -> 55.4 (Compute), unpaced headroom 428.6 -> 368.1 fps (-14%). Phones have far less headroom. Each piece must be
  measured on its own with `--perf-log` before it lands; the console shader and 39a are the first suspects.
- **PC-only, no Android side**: 39d, 39e (n/a on touch), 39g, 39h, 39i, 39j, 39k. The phone menus are Java. Each needs
  its Android equivalent (or an explicit "not on phone" decision) in the same round.
- **Untested**: Europe dump only, up to the Temple of Wind; the USA dump not played; Android not tested; ST not
  touched (but 39a, 39b, 39f, 39g are engine code and reach ST: ST must be play-tested too).
- **Defaults**: VSync on by default (changes pacing; ST #56 also adds VSync: one setting), right click swaps screens
  (could clash with a mouse mapping in the controls page), autosaves on (writes files every five minutes: needs a
  setting and a slot limit).
- `rom_sprites` reads pictures from the player's ROM at run time: fine (nothing from the ROM in the repository), keep
  the `check_no_game_data.py` gate.
- The fork deletes the README's phone screenshots: not to be taken.
- Overlaps: 39a with 56d (the matcher), 39b with 56i (widescreen patches), 39f VSync with 56d, 39d with ST's two-screen
  3D (56g) and the existing dual display.

### 2.4 The one decision these three force: which interpolation

56d (ST, +1216 in `gx_match`) and 39a (PH, +711) both rewrite the same file from the same base (it is identical in
both games today). They solve partly the same problems (pairing by place, camera as a turn) and partly different ones
(56d: Free mode, billboards, sprites, slow-machine pacing; 39a: skinned models, texture-matrix wrap, 20 Hz scenes,
dual 3D). Merging both line by line is not realistic.

Proposal: **56d is the base** (it is a PR now, has Free mode which closes ST #26, the jitter test, and the pacing
work); 39a's fixes are then ported on top as separate commits, each with its test from `tests/test_gx.cpp` and its PH
scene from `gx_pairs.cpp`. Both authors are asked to review the other's half. Measure both games before and after
each (scenes smoothed, matrices that jump, cost per frame, 1% low).

---

## 3. How the two games share one engine

### 3.1 What is shared, whatever the repository structure

The goal is fixed: **both games build from the exact same engine code every time; only game-specific parts differ.**
The split below holds for every option in 3.2; with the chosen option B (3.3) it is the `engine/` folder of the one repository.

The engine (an `engine/` folder):

- `recompiler/`, `runtime/`, `common/` (without the ROM table), `third_party/` (melonDS submodule + the ffcc patches),
  `cmake/`, shared `tools/`, the engine tests;
- `frontend/` as a library (`ntr_frontend`): the SDL app, menus, layout, presenter, launcher, optimizer, bug report,
  logs, perf log, input, second display, Android bridge;
- `android/engine/`: an Android library module (package `com.ntrrecomp.engine`) with the shared Java (`DsPad`,
  `DualDisplay`, `FpsBadge`, `PadMap`, `BugReport`, `GameBuilder`, `GameOptimizer`, `OptimizeService`, `UpdateCheck`,
  `LauncherLook`, the common parts of `GameActivity`, `LauncherActivity`, the menu and the input class);
- the build CLI from PR #47, reading the game's `game.json`.

Each game: `game/` (hooks, actions, stick, text, pad, temple / train / cutscene / voice, achievements,
`config/<code>/`, the ROM table, assets: icon, launcher art), `android/app/` (applicationId, the game's menu pages,
resources), `game.json`, docs, README.

Android package names are not affected by any option: the apps keep `com.phrecomp.ph` and `com.strecomp.st` as their
applicationId (updates install over the old app and keep saves); only the shared Java moves to the library's own
package.

### 3.2 Repository structure: decision (2026-12-02, revised): option B, one repository

**Direction set by the maintainer on 2026-12-02: option B, one repository for both games.** In their words: "1 app -
1 launcher - really just means 1 repo" (the universal launcher, Phase 2L, is one app for both games, so it belongs in
one repository). This replaces option C, chosen earlier the same day; A and C are kept below as the alternatives
considered (C's full design in 3.6, for reference).

Conditions, also the maintainer's: "do not make any admin decisions just yet. we should do all the work on a branch,
extensive testing etc before really pushing all that over." So:

- Everything in 3.3 is built and tested on the integration branch (`engine-integration` in the PH repository) first.
- **No admin action without the maintainer's explicit OK, one at a time**: no repository rename, no issue transfer,
  no archiving, no settings or branch-protection change, no merge to `main`, no push without asking.

**Proposed name: "Phantom Tracks"** (the maintainer's idea, after the Discord's title): repository
`dguillot-gh/phantom-tracks`, suite app title "Phantom Tracks", the two games keeping their names inside. A proposal
until the maintainer approves the rename (3.3, stage A2).

The three options that were compared:

- **A. Separate engine repository + submodules.** A new repository (for example `dguillot-gh/nds-recomp-engine`)
  holds `engine/`; PH and ST mount it as a git submodule at `engine/`, pinned to a commit.
- **B (chosen). Monorepo.** One repository with `engine/`, `games/ph/`, `games/st/`; separate tags and releases per
  game and for the suite. PH's repository becomes it (renamed), ST's is archived after its issues move over.
- **C. Two repositories, identical `engine/` folders kept in sync by a script**, with a CI tree-hash check (3.6).

#### The comparison (A, B, C)

##### Day-to-day work

| | A. Engine repo + submodules | B. Monorepo | C. Two repos + sync script and CI check |
|---|---|---|---|
| "Same engine every time" guaranteed by | both games pin the same engine commit; a CI check in each compares with the other's pin | structure: there is only one `engine/` | the CI check; between a merge and the sync the two can differ (the check then fails, red until synced) |
| An engine change | engine PR, then a pin bump PR in each game (can be automated) | one PR | PR in one game, then the sync PR in the other |
| A game-only change | PR in that game, as today | PR touching only `games/<game>/` | PR in that game, as today |
| Testing an engine change on both games before merge | engine CI must build both games (it checks out both game repos) | one CI run builds both | the sync PR's CI tests the other game, after the first is merged |
| CI | three pipelines; the engine's builds both games ROM-free | one pipeline with path filters (`engine/**` builds both, `games/st/**` only ST) | two pipelines as today, plus the diff check |
| Releases and tags | per game repo as today | per-game tag prefixes; release notes and the update checks must filter by prefix | as today |
| Clone and build | `git clone --recursive` (already needed for melonDS); a submodule bump is an extra step | one clone, larger | one clone, as today |
| Solo maintainer's overhead | bump PRs; three repos to watch; submodule state confusion (detached HEAD, forgotten bump) | lowest: one repo, one PR, one issue tracker | sync PRs after every engine change; easy to forget, but the CI check catches it |
| Risk of silent drift | low (a stale pin is visible and checked) | none | low while the check runs; a hand edit in one copy is caught, not prevented |

##### Contributors, forks and the open PRs

| | A | B | C |
|---|---|---|---|
| A contributor's engine change (like most of ST #56, Vizpok's 39a/39b/39f/39g) | PR against the engine repo (a new fork for them), then the bumps; or a PR to a game repo that the maintainer moves to the engine | PR against the monorepo (a new fork for them) | PR against either game repo, as today; the maintainer syncs it to the other |
| Existing forks (jeremie84tr's ST fork, Vizpok's PH fork, CyrosX's PH fork) | still valid for game-only changes; engine work must be re-pointed at `engine/` paths and the engine repo | the forked repository either becomes the monorepo (its forks stay forks, paths move to `games/<game>/` and `engine/`) or is archived (its forks are orphaned; contributors re-fork) | stay valid; only paths move into `engine/` |
| PR #47 (PH, build system) | lands in PH (Phase 1, before the move); its CLI moves to the engine repo in 2.5 | lands in PH before the move, as for A | lands in PH; its CLI is copied by the first sync |
| PR #56 (ST, 4 conflicts today) | engine pieces re-opened against the engine repo; ST pieces (train, cutscenes, voice matcher) against ST | re-opened against the monorepo; if ST is the archived side, the PR is closed and re-opened by its author | re-opened against ST as today, then synced to PH |
| Vizpok's fork (95 behind, asked for small PRs) | engine pieces against the engine repo, PH pieces (Europe hooks, showcase) against PH | small PRs against the monorepo | small PRs against PH as already asked, synced to ST |
| Where a contributor files an engine bug | engine repo (a third tracker) or either game repo, moved by the maintainer | one tracker with labels per game | either game repo; the maintainer labels it `engine` |

##### One-time migration costs

| | A | B | C |
|---|---|---|---|
| New repositories | one (the engine) | none (one existing repository renamed into the monorepo) | none |
| Issues and their history | stay in each game repo; engine issues can be transferred to the engine repo (GitHub "Transfer issue" keeps comments; same owner, so allowed) | the archived repo's open issues transferred to the monorepo (history kept); its closed issues and PRs stay readable in the archive; labels `ph`/`st` added by hand or script | none |
| Stars, watchers, forks count | kept on both game repos | the renamed one keeps its own; the archived one's cannot be moved | kept |
| Old links | none break | the renamed repo redirects; the archived repo's links still open (read-only) | none break |
| Releases and tags | none | the archived repo's releases stay downloadable; new tags need a game prefix; existing `v0.x.y` tags of the merged repo clash with the other game's (re-tag or keep the old names for history only) | none |
| Update check in shipped apps (`UpdateCheck.java` lists `repos/<repo>/releases`; the PC launcher likewise) | none | apps already installed keep asking the old repository: renamed one redirects (but would see the other game's releases unless the check filters by tag prefix: needs a release of the check first); archived one never sees a new release, so its last release there must say where to go | none |
| NDS Manager (reads `scripts/game.json` from each repo) | path changes inside the repos only | its entries must point at `games/<game>/game.json` in the monorepo | none |
| Git history of engine files | kept in the engine repo with `git filter-repo --path` (a copy of the history; the game repos keep the original) | one repo's history kept as is; the other merged in (`git merge --allow-unrelated-histories` under `games/<game>/`) | kept as is in both |
| Android | the library module comes in as a submodule path in Gradle | one Gradle build with two app modules | the library module is a plain folder in each |
| Effort (rough) | M: create, extract, two submodule swaps, CI | L: history merge, issue transfer, update-check release first, NDS Manager, tag scheme | S: the sync script, the CI check, the `engine/` move in each repo |

##### What each option asks of the maintainer afterwards

- **A**: learn and teach the submodule flow (bump after each engine merge, `--recursive`), watch three repos. The engine
  has its own issues and PRs; the game repos stay where players report.
- **B**: one place for everything; most of the cost is the one-time move (update check, issues, tags, NDS Manager).
  One of today's two public pages becomes an archive pointing to the monorepo.
- **C**: nothing changes for players and contributors; the maintainer runs the sync after every engine merge (or a bot
  opens the sync PR). The two copies are identical by check, not by structure.

`git subtree` (an engine repository pulled into each game as a subtree) was also considered: it has A's extra repository
and C's copies, and its push-back step is easy to get wrong, so it is not listed as a separate option. It could replace
the sync script in C if the engine ever gets its own repository.

### 3.3 Option B: the combined repository and the staged migration

#### Which repository becomes it

PH's (`phantom-hourglass-recomp`: 124 stars, 13 forks, against ST's 74 and 6 on 2026-12-02). It keeps its stars,
forks, issues, PRs, releases and tags; renamed later to `phantom-tracks` (GitHub redirects the old URL for git, the
web and the API). ST's repository is archived as the very last step: its stars, closed issues, PRs and releases stay
readable there.

#### The tree

```
engine/                 everything shared (3.1): recompiler, runtime, common, third_party (melonDS), cmake,
                        frontend library, launcher, android/engine (library module), build CLI (PR #47), tools, tests
games/ph/               game/ (hooks, actions, stick, text, pad hooks, temple, achievements), config/azee|azep,
                        known ROMs, game.json, assets (icon, launcher art, fonts), android app module (res, menu
                        pages), game tests, PH-PORT.md
games/st/               the same for Spirit Tracks (st_pad, train, cutscenes, voice, config/bkie|bkip|bkip1,
                        bps_patch data, ST-PORT.md, TESTING.md)
android/                settings.gradle: :engine, :ph, :st, :suite (each game app keeps its applicationId)
CMakeLists.txt          builds the engine once; GAMES=ph;st (or one) picks the games; targets PhantomHourglass,
CMakePresets.json       SpiritTracks and the suite (Phase 2L)
.github/workflows/      per-game builds, the suite build, path filters (engine/** builds everything)
docs/                   this plan, HANDOVER, WISHLIST (both games')
README.md               Phantom Tracks: both games, links to each game's page
```

No copy of the engine anywhere: the "same engine" gate (G3) becomes structural.

#### Bringing ST in, with its history

On the integration branch, after Phase 2.1-2.4 made the engines identical:

1. Restructure PH in place: `git mv` the engine files to `engine/` and PH's own to `games/ph/` (history follows with
   `git log --follow`).
2. `git subtree add --prefix=games/st <ST repository> <branch>` (ST's whole history, kept as a merge; the ST branch
   is the one with ABI 4 and the reconciliation, not an older `main`).
3. In `games/st/`: keep ST's game files, **delete ST's engine copies only after a check that each one is byte-identical
   to `engine/`** (any difference stops the step and goes back to Phase 2.1-2.4).
4. Build files: one top-level CMake, the Gradle modules, the workflows.

#### Releases and tags

- Per game: `ph-v0.5.0`, `st-v0.5.0` (each release carries only its game's exe and APK: `PhantomHourglass.apk`,
  `SpiritTracks.apk`). Suite: `suite-v1.0.0` (Phase 2L).
- PH's existing `v0.x` tags and releases stay as they are (history). ST's stay in the archived ST repository.
- Releases before the plan is done keep counting up from 0.x; when it is done, both games go to 1.0.0 together
  ([Version 1.0.0](#version-100-when-the-plan-is-done)).

#### The update check, shipped first (stage S0)

How it works today (`UpdateCheck.java`; the PC build has none): it lists the latest 10 releases of
`BuildConfig.UPDATE_REPO` and takes the newest that has the game's APK (`PhantomHourglass.apk`) and a `versionCode:`
line. So a release without that APK is already ignored, but in a repository with three release streams the 10 newest
may hold none of a game's, and the game would then see no update. S0, a normal per-game release from each current
repository before anything moves:

- filter by tag prefix (`v*` and `ph-v*` for PH; `v*` and `st-v*` for ST) and look further back (`per_page=50`);
- ST's check reads the combined repository too (a second `UPDATE_REPO`, or the repository named in the archived
  repository's last release), so ST players who installed S0 or later follow the move;
- older ST installs (before S0) keep reading the archived repository: its last release (stage A4) says where to go.

#### Stages

On the branch, no admin action (each with the gates of section 4):

| Stage | What | Test |
|---|---|---|
| S0 | Update check by tag prefix, in both current repositories (merged and released only with the maintainer's OK) | a test repository with `ph-v*`, `st-v*`, `suite-v*` pre-releases: each app sees only its own |
| S1 | Phase 2.1-2.4 in both repositories (ABI 4 is the first: `engine/abi4`) | gates G1-G10 |
| S2 | The combined tree on `engine-integration` (restructure PH, subtree ST, delete ST's engine copies after the byte check) | every ST file accounted for (kept in `games/st/`, or identical to an `engine/` file); `git log --follow` on a sample of files from each game |
| S3 | Builds: per-game targets and the suite from the one tree; workflows run on the branch by hand | CI artefacts against the two repositories' `main` (exe and APK contents, test count) |
| S4 | The test matrix (below), until clean | below |
| S5 | Phase 2L (universal launcher) on the same branch, or after A1 | Phase 2L tests |

Admin stages, **each only on the maintainer's explicit OK, one at a time, in this order**:

| Stage | Action | Undo |
|---|---|---|
| A1 | Merge `engine-integration` into PH's `main` | revert the merge |
| A2 | Rename `phantom-hourglass-recomp` to `phantom-tracks` (if the name is approved) | rename back (redirects follow) |
| A3 | First releases from the combined repository (`ph-v*`, `st-v*`) | delete the releases |
| A4 | Last release in ST's repository: notes and README pointing to Phantom Tracks | edit |
| A5 | Transfer ST's open issues to the combined repository (labelled `st`; GitHub keeps comments and redirects the old issue URL; numbers change) | transfer back |
| A6 | Archive `spirit-tracks-recomp` | unarchive |

#### What the rename to "Phantom Tracks" touches (A2)

- Repository URL: git remotes, web links and API calls to the old name are redirected by GitHub (as long as no new
  repository takes the old name). Checked in S4: an installed app's update check through the redirect (Android's
  `HttpURLConnection` follows same-protocol redirects).
- Suite app: a new Android id (for example `com.phantomtracks.app`); per-game apps keep `com.phrecomp.ph` and
  `com.strecomp.st`.
- Window titles: the suite's launcher "Phantom Tracks"; a running game keeps its own title ("Phantom Hourglass",
  "Spirit Tracks"). Exe names likewise.
- README, badges, `game.json`'s `github` field, NDS Manager's entries, links in docs and in-app (bug report, about),
  the `buildtest` remote's scripts, GitHub Pages if turned on later (Pages URLs do not redirect).

#### Open work moved over

- `engine/abi4` (both repositories): S1's first step; merged on each `main` with the maintainer's OK, or carried into
  the integration branch (PH's side merged, ST's side imported by the subtree).
- `engine-integration`: the integration branch (PH). ST's branch of that name is no longer needed once S2 is done
  (deleting it is a repository action: asked first).
- PR #47 (PH): Phase 1, on PH; its CLI becomes `engine/build` in S2.
- PR #56 (ST): PRs cannot be transferred. Its pieces (Phase 3) are re-opened against the combined repository by
  jeremie84tr, or ported by the maintainer with them as co-author; the PR is closed with a link once that is agreed.
- Vizpok's fork (PH): small PRs against PH now; after A1 against the combined repository (same repository, new paths).
- ST's open issues: A5.

#### The test matrix (S4)

| | Windows | Linux | Android: Pixel 8 | Android: Moto G Stylus 2025 (ask first) |
|---|---|---|---|---|
| PH build from the combined tree | exe, first-run build, play scripts, perf | build, play | install over the current app, on-device build (TinyCC + clang), play, perf, heat | same, low end |
| ST build from the combined tree | same | same | same | same |
| Saves, save states, Continue, settings carried over | install over the current exe/data folder | same | install over the current app: Continue resumes, saves and states listed and load, settings kept | same |
| ROM variants | PH USA (clean, D-pad, patched), Europe; ST USA (clean, D-pad, QoL), Europe rev 0/1 | a sample | the ROMs on the phone | the ROMs on the phone |
| Update check | n/a (PC has none) | n/a | test repository: own prefix only; through a renamed test repository's redirect | same |
| Suite (Phase 2L) | install one game, both, switch | same | same, game in its own process | same |

Before every admin stage the matrix is run again on the exact commit being merged or released.

### 3.4 The game-specific interface

What the engine asks of a game (one C++ header, `engine/frontend/include/ntr/game.hpp`, plus `game.json` and the Java
equivalent):

```cpp
namespace ntr::game {
struct Info {                         // from game.json at build time (generated header)
    const char* title;                // "Phantom Hourglass"
    const char* short_name;           // "ph": env prefix, log names, data folder
    const char* exe_name;             // "PhantomHourglass"
    const char* build_label;          // replaces PH_BUILD_LABEL / ST_BUILD_LABEL
    const char* github_repo;          // update check, bug report
};
const Info& info();
const KnownRom* known_roms(size_t& count);        // the ROM table (common/src/known_roms.cpp today)
bool select_release(const std::string& code, int revision);
void* find_hook(const char* name);                // hooks.txt names
void set_wide_extra(int extra);
// Per-frame and input services the frontend calls (today ph::/st:: functions called from main.cpp):
void on_frame(GameFrame&);                        // actions, stick, pad, text, HUD (game decides)
void set_buttons(uint32_t held, uint32_t pressed);
HudProfile hud_profile();                         // the HUD sides patch's per-game constants (third_party)
// Optional features, each a capability the menus ask about (achievements, train controls, voice, cutscenes...):
const Feature* features(size_t& count);           // name, PC/Android visibility, settings key, default
}
```

Java: the engine module defines `GameConfig` (the package's own `BuildConfig` values, menu pages to add) and the
native methods move to `com.ntrrecomp.engine.NativeInput`, so the JNI names are the same for both games (or
`RegisterNatives` in `JNI_OnLoad`). The game's `PhMenu`/`StMenu` become pages added to the shared menu.

Names: one namespace `ntr::` for the engine (already used by the runtime), the game code keeps `ph::`/`st::`. Env vars:
engine ones `NTR_*` with the old `PH_*`/`ST_*` still read for one release. Settings files keep their names and keys
(players' settings and saves must survive: the data folder layout does not change).

### 3.5 Migration order (each step leaves both games building and playable)

1. Reconcile the drift in place, in both repositories (no move yet): take the union of the drifted engine files so
   `runtime/`, `recompiler/`, `common/rom.hpp`, `third_party/` become byte-identical after name mapping (ABI 4).
2. Introduce the game interface inside each repo: move `ph::`/`st::` calls in `main.cpp`/`menu.cpp` behind
   `ntr::game::`, and the `PH_`/`ST_` names behind generated `game_info.hpp`. Now `frontend/` is identical after
   mapping, except `game/`.
3. On the integration branch (option B, 3.3 stage S2): PH's engine files under `engine/`, PH's own under `games/ph/`
   (`git mv`), ST brought in with `git subtree add --prefix=games/st`, ST's engine copies deleted after a byte check
   against `engine/`.
4. One build for both games from the one tree (per-game targets; the suite in Phase 2L).
5. Android: engine library module (`engine/android/engine`) + `games/ph` and `games/st` app modules.
6. CI: per-game and suite workflows with path filters (an `engine/` change builds both games).

### 3.6 Option C in detail (considered; replaced by B on 2026-12-02, kept for reference)

#### What goes in `engine/` (identical, byte for byte, in both repositories)

```
engine/
  CMakeLists.txt          add_subdirectory for everything below; the game's top-level CMakeLists includes it
  .gitattributes          line endings for the engine (synced with it, so both checkouts agree)
  ENGINE.md               what the engine is, the sync rules below, how to contribute to it
  recompiler/             today's recompiler/
  runtime/                today's runtime/
  common/                 today's common/ without known_roms.cpp (the ROM table goes to game/)
  third_party/            CMakeLists.txt (the ffcc patches, game differences behind flags), ffcc *.inc, shaders,
                          melonDS (submodule; the gitlink is part of the tree, so both pin the same melonDS commit)
  cmake/                  EmbedFont.cmake, the PR #47 metadata/install modules
  frontend/               the frontend library: main loop, menus, layout, presenter, launcher, optimizer, bug report,
                          logs, perf log, input, second display, Android bridge, include/ntr/game.hpp (3.4)
  android/engine/         the Android library module (shared Java, package com.ntrrecomp.engine)
  build/                  the build CLI from PR #47 (python), reading the game's game.json
  tools/                  shared tools (check_gles_*, check_no_game_data, gen_icon, import_dsd, ondevice/, rominfo,
                          bps_patch, sync_engine.py)
  tests/                  engine tests (test_gx, test_gx_jitter, test_input, difftest, button map, layout ...)
```

Outside `engine/`, per game: top-level `CMakeLists.txt` and `CMakePresets.json` (project name, version, presets),
`game.json`, `engine.lock`, `game/` (hooks, actions, stick, text, pad, game features, `config/<code>/`, ROM table,
assets), `android/app/` + `android/settings.gradle` (includes `../engine/android/engine`), `scripts/` (thin wrappers
calling `engine/build`), game tests, `.github/`, docs, README, `.gitmodules` (the melonDS path, same text in both).

Rule: nothing under `engine/` names a game. Game differences are values the game passes in (`game.json`,
`ntr::game::Info`, feature flags, `HudProfile`); `tools/check_engine_neutral.py` (in CI) fails on `ph_`, `st_`,
`Phantom`, `Spirit`, `com.phrecomp`, `com.strecomp` under `engine/`.

#### The tree-hash check

Git stores a folder as a tree object whose hash covers every path, file mode, file content and submodule commit below
it. So "the two `engine/` folders are identical" is exactly `git rev-parse <PH ref>:engine` ==
`git rev-parse <ST ref>:engine`. The check fetches the other repository's `main` (public, no token) and compares.

`engine.lock` (at the repository root, outside `engine/`, so it does not change the hash) records the last tree both
repositories agreed on:

```
base_tree = <tree hash>       # engine/ tree hash both repositories had at the last sync
synced_from = dguillot-gh/phantom-hourglass-recomp@<commit>   # where that tree came from
```

From the two trees and the two `base_tree`s each repository knows its state:

| This repo's `engine/` | Other repo's `engine/` | State | What happens |
|---|---|---|---|
| = other's | = mine | **in sync** | check green |
| ≠ my base | = its base | **ahead**: an engine change was merged here | check shows "waiting for the other repo to sync" (yellow: neutral, not a failure); the other repo's sync workflow picks it up |
| = my base | ≠ its base | **behind** | sync workflow opens a sync PR here; check red on `main` until it is merged |
| ≠ my base | ≠ its base | **diverged**: engine changes merged on both sides before a sync | check red on both; the maintainer runs `sync_engine.py merge` (a three-way merge of the two trees on the common base tree) once, by hand |

Where the check runs:
- **On every PR that does not touch `engine/`**: the PR's `engine/` must equal the other repository's `main`
  (a game PR cannot carry engine drift in by accident).
- **On every PR that touches `engine/`** (labelled `engine` by the workflow): the base must be in sync (no engine change
  waiting to be synced: "sync first" otherwise, which keeps engine changes in a single line), and the **other game is
  built with this PR's `engine/`**: CI checks out the other repository's `main`, replaces its `engine/` with the PR's,
  and runs the ROM-free build (Windows exe, Android shell APK, Linux) and the unit tests. An engine change is tested on
  both games before it is merged.
- **On `main` after each push and on a schedule** (every 6 hours): the state table above.
- **Release workflow**: refuses to build a release unless the state is "in sync" (both games ship the same engine).
- `engine.lock` can only change in a sync PR (the check fails a PR from anyone else that edits it).

#### The sync script and its direction

`engine/tools/sync_engine.py` (Python, no dependencies beyond git); it never pushes:

- `status`: prints the state above.
- `pull`: for a repository that is **behind**: fetches the other repository's `main`, replaces `engine/` with its tree
  (`git read-tree --prefix=engine/ -u`), writes `engine.lock` (`base_tree` = that tree, `synced_from` = that commit),
  commits on a branch `engine-sync/<short commit>` as `Engine: sync from <repo>@<commit>` with the synced PRs' numbers
  and their authors as `Co-authored-by` lines. Refuses when this repository is ahead or diverged.
- `ack`: for the repository that was **ahead**, once the other has merged its sync: sets its own `base_tree` to the
  now common tree (a one-line `engine.lock` commit).
- `merge`: for **diverged**: a three-way merge of the two `engine/` trees on the common `base_tree`; conflicts left
  in the working tree for the maintainer; then both repositories get the result through a normal sync.

Direction: **both ways.** An engine change can be merged in either repository; that repository is then "ahead" and the
other pulls. There is no "upstream" game.

Automation, `.github/workflows/engine-sync.yml` in each repository (the same file): on a schedule (hourly) and by
hand (Run workflow), it runs `sync_engine.py status`; when behind, it runs `pull` and opens the sync PR in its own
repository with its own `GITHUB_TOKEN`; when the other has caught up after being ahead, it opens the `ack` PR. Nothing
crosses repositories with a token: each repository only reads the other (public) and writes to itself. The maintainer
merges the sync PR after its CI (a normal build of that game) is green.

A round, for example jeremie84tr's interpolation piece:

1. PR to ST touching `engine/runtime/gx_match.cpp`. CI: ST build, PH built with the PR's `engine/`, unit tests.
2. Merged in ST. ST is "ahead"; ST's check is yellow, PH's `main` check turns red ("behind").
3. Within the hour PH's sync workflow opens "Engine: sync from ST@abc1234 (#NN by jeremie84tr)". CI: PH build.
4. Merged in PH. Both in sync; ST's next scheduled run opens the `ack` PR (one line). Merged. Both green.

Engine PRs from the maintainer go the same way; with one maintainer step 3 can be run by hand right away
(`python engine/tools/sync_engine.py pull`, then open the PR) instead of waiting for the schedule.

#### Contributors' engine PRs

- A contributor opens a PR on whichever repository they use, as today; engine and game changes are both welcome
  there. They do not need to know about the other repository or the sync: CI tells them (label `engine`, the other
  game's build as a check).
- If the other game's build fails because of the change, the PR needs the fix (or a game flag) before merging, the same
  as any failing check. The maintainer can help with the other game's side.
- A PR that touches both `engine/` and the game is fine; only the `engine/` part is synced.
- Credit: the sync commit carries the original authors as co-authors, and the sync PR links the original PR.
- Existing forks (CyrosX's PH fork, jeremie84tr's ST fork, Vizpok's PH fork) keep working. The move of files under
  `engine/` (2.5/2.6) is a `git mv`: an open branch rebases once, with rename detection carrying most changes.
- Open PRs: #47 lands in PH during Phase 1 (before the move) and its CLI becomes `engine/build` in 2.5. #56 is
  re-cut as pieces against ST after Phase 2 (Phase 3), each piece synced to PH. Vizpok's pieces go to PH, as already
  asked in issue #39, and are synced to ST.
- Engine issues stay where they are reported, labelled `engine`; the fix links them in both repositories.

#### Costs of C, and what keeps them small

- Every engine change costs one extra PR (the sync) and, after it, a one-line `ack` PR: both opened by the workflow.
- Between a merge and its sync, one game's `main` is red: releases are blocked until the sync is merged.
- Two engine changes merged on both sides before a sync need a hand merge: avoided by the "sync first" rule on
  engine PRs; with one maintainer merging, rare.

---

## 4. Phases 1 to 6

Sizes: S under a day, M one to three days, L a week, XL more. "Test" always includes: CI build (Windows exe, Android
shell APK, Linux), unit tests, and a play script from a save state on PC and phone for the areas touched.

### Testing: every phase, every item

Every item in every phase passes these gates before it is merged, and every phase ends with a test build that
players can try before a release. No item skips a gate because it "only touches the engine": in this project the
engine is what both games run on.

#### The gates

| # | Gate | What it checks | Where | When |
|---|---|---|---|---|
| G1 | **CI build** | Windows exe, Android shell APK, Linux (both games), later macOS | GitHub Actions (`build.yml`, run by hand on the branch) | every branch, every push before merge |
| G2 | **Unit tests, PC and Android** | **Every item adds unit tests for what it changes, on each side it touches.** Engine and PC code (C++): `tests/` (`test_common`, `test_gx`, `test_input`, `test_button_map`, `test_actions`, ...), run by CTest. Android's own Java: JVM tests in `android/app/src/test` (JUnit 4, `gradlew :app:testDebugUnitTest`; the first is `ReleasePickTest`, stage S0), with the logic kept in plain-Java classes so it tests without a phone. Build CLI (PR 47): `scripts/tests` (Python `unittest`). The engine's C++ is the same code on the phone, so its CTest run covers Android too | CI: C++ tests in the Windows job (to add: the Linux job), JVM tests in the Android job before the APK is built, Python tests in `build-tools.yml` | every branch |
| G3 | **Same engine** | until the move (stage S2): `runtime/` and `recompiler/` byte-identical in both repositories after name mapping (a script in `tools/`); after it, structural (one `engine/`) | CI | every branch from 2.1 on |
| G4 | **Recompile diff** | the recompiler's output for every dump on hand (PH USA clean/D-pad/patched, Europe; ST USA clean/D-pad/QoL, Europe rev 0/1), old vs new: functions, hooks placed, warnings, and a diff of the generated C. Expected changes listed in the PR; anything else is a bug | maintainer's PC, from the player's own ROMs (nothing leaves the machine) | every item touching `recompiler/`, `common/`, `config/` or the ABI |
| G5 | **Difftest** | generated code against the interpreter on the same input (`tests/difftest`) | PC | recompiler items |
| G6 | **Play scripts** | scripted runs from save states (`--input-script`, screenshots compared with the last release's) per game and per region, each renderer (OpenGL, Compute, Software; GLES shaders on PC) | PC | every item; the item's own areas plus a fixed set (title, field, a dungeon room, a menu, a cutscene, sea / train) |
| G7 | **Performance** | `--perf-log`: median fps, 1% low, unpaced headroom, cost per frame, against `main` on the same PC and phone; a drop beyond noise (±1%) needs a reason in the PR or a fix | PC + phone | every item touching runtime, presenter, interpolation, renderer |
| G8 | **Phone** | install over the previous build (saves and settings kept), the first-run game build on the phone (recompiler + TinyCC, then the clang build), play scripts, perf log, a 30-minute session for heat (thermal status) | **Pixel 8** (the test phone: test builds go here first); the Moto G Stylus 2025 (low end, Adreno 710; the maintainer's gaming phone: test builds only when agreed); the Galaxy S26 FE is the maintainer's daily phone, not a test device | every item; every phase's test build |
| G9 | **Parity** | each new setting is on PC and phone (or marked PC only with a reason), same default | both | every item adding a setting |
| G10 | **Manual play** | the maintainer plays the areas the item touches, both games, a USA and a Europe dump | PC + phone | every item before merge |
| G11 | **Test build** | a `fastcc-*`-style test build of each game (installs beside the release on phones) handed to testers; their reports fixed or ticketed before the release | testers | end of every phase |

Unit tests are the first gate an item meets, so code is written to be testable: game logic and choices in plain
classes and functions (no SDL, OpenGL, JNI or Android types), the platform glue thin around them. Where a piece cannot
be unit tested (drawing, the phone's installer), the item says which play script or phone check covers it instead.

#### What each phase adds to them

| Phase | Extra tests |
|---|---|
| 1 Build system | first-run build on a clean Windows machine (no tools installed) from the README's steps, with the Python CLI; the Android shell APK's on-device build; CI on Windows, Linux, macOS |
| 2 Shared engine | G3 on every item; G4 for 2.1-2.3 (every dump, both games); 2.5/2.6: build artefacts identical to before the move (exe and APK contents, test count); 2.7: install over the last release on the Pixel 8 (saves, settings, launcher art kept); 2.8: a deliberate engine difference makes the check fail, a sync PR clears it; 2.9-2.11: an update without generator changes builds nothing, a module after a cached rebuild is byte-identical to a clean build; 2.12: a local backup run lists no ROM or game files |
| 3 PR #56 | `test_gx`, `test_gx_jitter`; interpolation metrics (scenes smoothed, matrices that jump, cost) on both games; Free mode at 120/144 Hz on PC and 120 Hz on the Pixel 8; ST USA and EU rev 1 for every piece (the PR tested EU rev 0 only); PH regression for `vblank_wake_lead` and the microphone (every blow in PH) |
| 4 PH #39 | the -14% headroom and 1% low measurements of 2026-11-30, per piece, on PC and the Pixel 8; ST play scripts for every engine piece (the fork never ran ST); each Android counterpart on the Pixel 8 |
| 5 Graphics extras | picture comparisons (screenshots) per filter and upscaler; cost per frame on the Pixel 8 (Mali) and the Moto G (Adreno 710: the one phone for Snapdragon GSR); Lossless Scaling on Windows; Swappy pacing log on the Pixel 8 at 60/120 Hz |
| 6 Without melonDS | every piece against the melonDS reference build (6.2): frames from the play scripts identical at native resolution (2D, 3D), audio within tolerance, saves interchangeable; both games, every region; cost per frame and 1% low on PC, the Pixel 8 and the Moto G no worse than before |

#### Item 2.1 (ABI 4), the first to go through them

G1/G2 CI on `engine/abi4` (both repositories). G3: `runtime/` and `recompiler/` byte-identical (done). G4 (done
2026-12-02, PH USA D-pad and ST USA clean, D-pad, QoL): ST's output is unchanged but for the game info line
(`game_code` added). PH's changes in 17 jump tables and nothing else: the old recompiler read up to 704 "cases" past
each `cmp rY,#hi; bgt; subs rX,rY,#lo; addpl pc,...` table; the new one reads exactly `hi - lo + 1` (checked on all
17), so the extra labels and the code decoded from past the tables are gone and no real case is lost. One overlay
(15) gets 6 probes instead of 4.

Results so far (2026-12-02): G1/G2 passed on both branches (Windows, Android shell APK, Linux; unit tests PH 6/6, ST
5/5). G8 on the Pixel 8, the branch's APKs installed over PH 0.3.0 and ST 0.4.0 (saves, states and settings kept, and
backed up first): each app rebuilt its game on the phone with the new recompiler (PH: recompile 1.9 s, 75 MB of C
instead of 76, clang build 229 s, module 41 MB instead of 42; ST: recompile 2.5 s, 100 MB of C, clang build 358 s,
55 MB), Continue resumed the old save states, and both played: PH at 59.7-59.8 fps (Compute 2x; walking, sword, the
pause menu), ST at 59.5-60.2 fps (Compute 4x, interpolation on; walking indoors), nothing in the logs, thermal
status 0. Seen and already known: PH's pause veil covers only the 4:3 middle in widescreen (fixed by 4.2). Still to
do: PC play scripts (G6), Europe dumps (G4), a longer session. G6/G10 on PC. G8 on the Pixel 8: install the branch's shell APK, let it build the
game on the phone (both compilers), play scripts and a short session in both games.

### Phase 1: build system (PR #47)

Done first because every later phase builds with it, and generalising it now saves porting it to ST later.

| # | Item | Depends on | Size | Test |
|---|---|---|---|---|
| 1.1 | **Done** (rebased by the maintainer, CyrosX the author, 2026-12-02). Ask CyrosX to rebase on PH `main` (conflict `tests/CMakeLists.txt`; keep the Linux AppImage job and CI unit tests) and to split the PR: A metadata+install, B CLI, C/D CI and script removal, E Android, F docs | - | S (review) | PR CI green on Windows, Linux, macOS |
| 1.2 | **Done** (merged in #47, 2026-12-03; game DLL byte-identical to `main`). Land A (CMake metadata, `InstallGame`, `ValidateLocalGame`, SDL version from metadata) | 1.1 | M | Windows release + Android shell built by CI; first-run game build on Windows from the PC launcher; existing saves and settings found |
| 1.3 | **Done** (merged in #47; README already on the CLI). Land B (the Python CLI); the PowerShell scripts go (the maintainer, 2026-12-02: no wrappers, the CLI is the way) | 1.2 | M | `python scripts/ph.py doctor/setup/build/package/android/smoke-test` on Windows (CI and the maintainer's PC); README's build steps rewritten for the CLI |
| 1.4 | **Done** (#94: `scripts/build.py` + `ntrbuild`, `cli` section in `game.json`, 57 tests). Generalise the CLI: `scripts/build.py` + `game.json` (no `ph` in the code) | 1.3 | M | the CLI's 48 tests + a test with ST's `game.json` |
| 1.5 | **Done** (dguillot-gh/spirit-tracks-recomp#71, 2026-12-03; back-ported to PH in #98, so `ntrbuild` and its tests are identical in both; a plain dump builds the best version the player's files allow; tag build `build-1` green. Still to do on the maintainer's PC: first-run builds from clean, D-pad and EU dumps, and a private APK on the Pixel 8). Same CLI in ST (copy for now; it moves to the engine in Phase 2): ST's ROM variants (`release-dpad/clean/eur`, `bps_patch.py`) as `game.json` data | 1.4 | M | ST CI: Windows exe, Android shell; first-run build with clean, D-pad and EU dumps |
| 1.6 | **Done** (PH in #47; ST in #71; tag builds `build-4` (PH) and `build-1` (ST) green on Windows, Linux and Android, 2026-12-03). CI rewrite (D), Android `ndkVersion` from `game.json` (E), docs (F) | 1.5 | S | both games' release workflow on a `build-*` tag (asked first) |
| 1.7 | **Done** (PH #100, ST #73, 2026-12-04). melonDS to master 8818c4f: 1e65444 (start values for every field in the GL renderers and texture cache), 497aa6c (DS square-root overflow), 361ffa9 (DSi DMA); every build patch still applies; PH `flake.nix` follows | 1.6 | S | CI both games; PC test kit 60 runs, screenshots identical to the old melonDS on Software, OpenGL and Compute; Pixel 8 and Moto G, phone renderer and Software, both games |
| 1.8 | **Done** (PH #101, ST #74, 2026-12-04). SDL `release-3.4.18` -> `release-3.4.22` (`build.sdlVersion`, fixtures, the Android job's SDL clone, PH `flake.nix`) | 1.6 | S | CI both games; 81 unit tests; gamepad in game on PC (8BitDo, XInput) in PH and ST; phones as 1.7 |

Done when: both games build with the same CLI and presets on CI and on the maintainer's PC, and the READMEs show the CLI. Decided 2026-12-02: PR 47 was rebased by the maintainer (CyrosX credited as author) and the `.ps1` scripts are replaced outright, without wrappers.

Status 2026-12-04: 1.1-1.8 done. Phase 1 closes with the maintainer's ST real-ROM build checks (clean, patched,
D-pad and EU dumps). Found while testing 1.7/1.8: 4.12, 5.5; decided: 3.13. Phase 2: 2.1-2.3 done; next 2.4.

### Phase 2: shared engine

| # | Item | Depends on | Size | Test |
|---|---|---|---|---|
| 2.1 | **Done** (PH #97, ST #70, 2026-12-03: ABI 4 in both). Runtime and recompiler reconciliation: ABI 4 (ST's 8 probes + `rom_sha1`, PH's `game_code`), ST's jump-table and deferred hooks into PH, PH's macOS fiber into ST. Two branches (one per repo), same diff | Phase 1 | M | both games recompiled from every known dump (CI: recompiler on synthetic tests; local: one `--jobs 1` build per game); difftest; a play script per game |
| 2.2 | **Done** (PH #103, ST #76, 2026-12-04: one patch file and `runtime/`; `ntr::HudProfile`, `wide_follow_scene`; PH letterbox fills the wide picture; PC kit 48/48 and Pixel 8 same as main). `third_party/CMakeLists.txt`: one file; ST's patches gated by flags the game sets (`ffcc_join_screens`, `FfccWideExtra` follow-scene), **ST's widescreen cutscene patch on in PH too** (the letterbox window that spans nearly the DS width spans the wide picture: ST 75c652b; PH's cutscenes still show 4:3 with black sides), `HudProfile` instead of `ph_bar`/`st_hanging` in the shared string; `MELONDS_DIR`; `NTR_GLES_SHADERS` | 2.1 | M | widescreen in both games: HUD sides (PH bottom bar left; ST horn cord, lever, menu right), cutscene letterbox (PH cutscenes fill the wide picture, like ST's), two-screen 3D in ST; GLES shaders check |
| 2.3 | **Done** (PH #102, ST #75, 2026-12-04: `common/` identical; tables in `game/known_roms.cpp`). `common/`: ST's `rom.hpp` (size, revision, CRC fallback) in both; ROM tables move to the game | 2.1 | S | ROM detection with every dump in both tables (unit test with hashes only) |
| 2.4 | **Mostly done** (PH #107-#111, ST #80-#86, 2026-12-04): the shared frontend in `ntr::`, `gl_present`, `layout.hpp`, `menu.hpp`, the bridge. `main.cpp`, `menu.cpp` and `frontend/CMakeLists.txt` stay per game under `games/` and are reconciled in the one repository, one PR each (the maintainer's call: fewer PR rounds). Frontend: `ntr::game` interface; `main.cpp`, `menu.cpp`, `gl_present`, `layout.hpp` reconciled (PH: achievements page as a game feature, mouse wheel; ST: 16:10, `hold_wide`, two-screen layout); `PH_BUILD_LABEL`/`ST_BUILD_LABEL` -> generated `game_info.hpp` | 2.2 | L | every menu page on PC in both games; widescreen modes; second display; bug report; launcher; perf log same as before (1% low within noise) |
| 2.5 | **Done on the branch** (2026-12-04): PH merged in, moved with `git mv`; ST's 252 commits imported; 194 identical files deleted, the rest reconciled into one engine copy or kept as the game's. Stage S2 on `engine-integration`: PH restructured (`engine/`, `games/ph/`), ST imported with `git subtree add --prefix=games/st` (history kept), ST's engine copies deleted after the byte check | 2.4 | M | every ST file accounted for; `git log --follow` on files of both games; nothing outside `games/st/` changed by the import |
| 2.6 | **Done on the branch** (2026-12-04), differently: each game is its own CMake project (`games/<game>/CMakeLists.txt` includes `engine/engine.cmake`), not one configure for `GAMES=ph;st`; the engine's CMake modules and the build CLI read the game's names from its `game.json`. Gradle modules wait for 2.7. Workflows `build-ph.yml`/`build-st.yml` run by hand (tag triggers return, one prefix per game, with the release stage). Stage S3: one top-level build, per-game targets (`GAMES=ph;st`), Gradle modules, per-game workflows with path filters, run by hand on the branch | 2.5 | M | CI artefacts of both games equal in content to the two repositories' `main` (exe, APK, test count); a fresh clone builds |
| 2.7 | **Done on the branch** (2026-12-05, PR #115): `engine/android/` `:engine` library module (`com.ntrrecomp.engine.NativeInput` & `GameBuilder` JNI, `app-common.gradle`, `GameConfig`, 16 shared classes, 15 JUnit 4 tests); thin `games/{ph,st}/android` app modules (`applicationId` unchanged); `ntrbuild` + CI updated; fixed ST shell-mode ROM group matching and ST `importRom` `Migrate.keepPrevious` ordering before `dest` replacement. Verified on PC (`ntrbuild` 82/82 PH & ST, `:engine:testDebugUnitTest` 15/15 PH & ST, PC CMake/CTest 7/7 PH & ST) and Moto G Stylus 2025 (suffixed `.test` install-over from `main`, saves/prefs SHA-1 preserved, clang `-O2` on-device build PH 381 s / ST 505 s, paced 60-frame Continue bench PH 60.1 fps / ST 46.7 fps, zero JNI errors). | 2.6 | L | install over the previous release on a phone: saves, settings, launcher art; every menu page; dual display; controller; on-device build |
| 2.8 | Stage S4: the test matrix (3.3) on the branch; then the admin stages A1-A6, each only on the maintainer's OK | 2.7 | M | the matrix, again on the exact commit before each admin stage |

Done when: one repository holds `engine/` once and both games under `games/`, both games build and pass the matrix
from it, and the admin stages A1-A6 are done (each approved by the maintainer). Option B, 2026-12-02.

### Phase 2 follow-up: a game build cache (PC and phone)

Today any new app or exe rebuilds the whole game module: Android compares `lastUpdateTime:versionCode`
(`LauncherActivity.moduleStale`, `GameBuilder.appStamp`), the PC compares the exe's id (`main.cpp`, `stale`). The
phone then runs the recompiler, the TinyCC quick build and the clang -O2 build of ~100 MB of C again (minutes, a
notification, heat), and `OptimizeService` deletes the objects afterwards. But of PH's last 11 releases (v0.1.0 to
v0.4.7) only 2 changed anything the generated C depends on (`recompiler/`, `frontend/config/`,
`runtime/include/ntr/recomp.h`); the other 9 rebuilt the same game for nothing.

A cache keeps the full benefit (the same clang -O2 objects, the same module), it only skips work whose inputs did not
change. Engine code (Java build classes, `game_builder.cpp`, `pc_optimizer.cpp`, the recompiler): done once, after 2.7.

| # | Item | Depends on | Size | Test |
|---|---|---|---|---|
| 2.9 | **Rebuild only when the game's inputs change.** Replace the app-version stamp with a fingerprint of what the module is made from: ROM SHA-1, the recompiler's own version hash (generated at build time from `recompiler/` sources), the game config (`config/<code>/*.txt`), `NTR_ABI_VERSION` and the runtime headers the C includes, the compiler (TinyCC / clang version) and flags. Same fingerprint after an update: keep the module, no build. The module's own ABI check at load (`NTR_ABI_VERSION`, `rom_sha1`) stays as the safety net. PC and phone | 2.7 | S | update the app with a frontend-only change: no rebuild, game starts; change a hook in `hooks.txt`: rebuild; corrupt fingerprint file: rebuild (never a stale module) |
| 2.10 | **Object cache for the builds that do happen.** Keep each compiled object under a key = hash(its `.c` + `funcs.h` + `recomp.h` + compiler id + flags) (`files/objcache/` on the phone, the data folder on PC); a rebuild compiles only the files whose key is new, then links. One generation kept (the last module's objects), so storage stays about one set of objects | 2.9 | M | a rebuild after a one-function recompiler change: only the touched shards recompile; module identical (byte for byte) to a clean build; storage measured |
| 2.11 | **Stable shards, so a small change touches few files.** Today `emit_c` cuts the function list into equal-count shards (`funcs_%03zu.c`) and every shard includes the whole `funcs.h`: adding one function moves every later shard's boundary and changes `funcs.h`, so 2.10 would miss on nearly every file. Shard by address range (or overlay) instead, and give each shard a header with only the functions and hooks it calls | 2.10 | M | recompile with one hook added: count of changed `.c` files (target: a handful, not 65); difftest; game speed unchanged (hot shards kept) |

Order of value: 2.9 alone removes most rebuilds (9 of the last 11 releases). 2.10 + 2.11 shorten the rest.

Everything built from the ROM stays on the player's device: the ROM, the generated C, the objects, the cache and the
module are never uploaded or shared (bug reports carry text only: versions, settings, logs). One gap found while
checking this: both apps have `android:allowBackup="true"` with no backup rules, so Android's device-to-device transfer
(and cloud backup, when under its 25 MB limit) may copy `files/` including `rom/` and `game/`. Item 2.12 (S, any
time): backup rules (`dataExtractionRules` for Android 12+, `fullBackupContent` before) that keep saves and settings
and exclude `rom/`, `game/`, the generated C, the objects and the cache. Test: `adb shell bmgr backupnow` with a
local transport, then list what was backed up.

### Phase 2L: universal launcher (both games in one app, each optional)

The idea (board item "Universal launcher: both games in one app, each game optional"): one app on PC and Android with
a game list (Phantom Hourglass, Spirit Tracks); for each game **Install** (pick your own ROM, checked by SHA-1 against
that game's table), then **Play**. A player who only owns one game never sees a request for the other's ROM. The same
shape as SafeHouse (a launcher for the Sly Cooper games: pick a game, install from your own disc, play) and as the
Persona 2 IS + EP app (two games in one app).

#### Where it lives (option B: the one repository)

- **The launcher is engine code**: `engine/launcher/` (PC) and the launcher activity of `engine/android/engine`. It
  names no game: it lists the games the build registers, from their `game.json` (title, cover art, ROM table, settings
  keys).
- **A game is a plug-in to the build**: `games/ph/` and `games/st/` (3.3); the suite target registers both
  (`ntr::game::registry()` instead of one `ntr::game::info()`), a per-game target one.
- **Releases**: `suite-v*` tags in the same repository, beside `ph-v*` and `st-v*` (3.3).

#### One app, or the per-game apps too

| | Suite only | Suite + per-game apps (recommended for a transition) |
|---|---|---|
| Player who wants one game | installs the suite, installs only that game | can keep the app they have |
| Download size | one APK about the size of one today (the big parts, clang + lld + TinyCC + the engine, are shared; each `game/` adds little) | as today, plus the suite |
| Maintainer work | one build | the per-game apps become the same build with one game registered (a CMake/Gradle switch), so no extra code; one extra CI job each |
| Existing installs and update checks | must move (below) | keep working; their last release tells players about the suite |

Proposal: ship the suite next to the per-game apps for a few releases; once players have moved, freeze the per-game
apps (a last release that points to the suite).

#### Per-game install, build and saves

- Data folder: one root with a folder per game (`games/ph/`, `games/st/`), each with today's layout (`rom/`, `game/`,
  `saves/`, `states/`, `settings.ini`, logs). Shared across games: controller mappings and display defaults, which a
  game's own `settings.ini` can override.
- Install: pick a ROM; the SHA-1 (or CRC-32 and size for patched dumps) is checked against that game's table; the ROM
  is copied into that game's `rom/`. The other game stays "Not installed" and asks for nothing.
- Build: the same first-run build as today, per game (`libph_game.so` / `libst_game.so`, `ph_game.dll` /
  `st_game.dll`), with the build cache of 2.9-2.11 per game.
- Play: one game per process. melonDS and the runtime hold global state, so switching games restarts it: on Android
  the game runs in its own process (`android:process=":game"`) started by the launcher; on PC the launcher starts the
  same exe with `--game ph|st` (as the PC launcher already starts the game today).
- Uninstall a game: deletes its ROM, module and C, keeps its saves unless asked.

#### Moving existing installs

- **PC**: on first run the suite finds the PH and ST data folders of today and offers to import each (copy, never
  move: the old app keeps working). ROM, saves, states, settings; the module is rebuilt (cache permitting).
- **Android**: apps cannot read each other's private files, and the per-game apps keep their ids
  (`com.phrecomp.ph`, `com.strecomp.st`). The suite gets an id of its own. A last per-game release adds **"Move to the
  suite"**: it hands saves, states and settings to the suite through a content provider protected by a signature
  permission (both apps are signed with the same key: to be checked for the release keys), never through shared
  storage. The ROM is moved the same way, or picked again; it never lands in a public folder.
- **Update checks**: the suite reads `suite-v*` releases; the per-game apps their own prefix (stage S0 in 3.3, shipped
  before anything moves).

#### Phase and size

After Phase 2: it needs the game interface (2.4), the engine's Android module (2.7), the sync and CI (2.8), and is
better with the build cache (2.9-2.11). It can go before or beside Phase 3; doing it before Phase 4 means #39's PC
interface lands in the suite's launcher and menus once. **Size: XL (about 2-3 weeks).**

| # | Item | Depends on | Size | Test | Status |
|---|---|---|---|---|---|
| L1 | Game registry in the engine (`ntr::game::registry()`), one or two games per build; per-game data folder | 2.4, 2.8 | M | each per-game build unchanged (G1-G7); the suite build registers both | Done |
| L2 | PC launcher: game list, Install / Build / Play / Uninstall per game, `--game` | L1 | M | clean Windows: install only PH, only ST, both; switch games; saves per game | Done |
| L3 | Android launcher: the same, the game in its own process | L1, 2.7 | L | Pixel 8 / Moto G Stylus 2025: one game only, both, switching, kill and resume; memory after a switch | Done |
| L4 | `suite.yml`: the suite built on every change (path filters: `engine/**` and both `games/**`) | L1, 2.6 | S | a change in either game rebuilds the suite | Done |
| L5 | Import on PC; "Move to the suite" on Android (signature-permission provider + SAF `.zip` fallback) | L2, L3 | M | Pixel 8 / Moto G Stylus 2025: PH 0.x and ST 0.x with saves, moved; byte-identical saves; old apps still work | Done |
| L6 | Update checks: per-game apps ignore `suite-v*` (a per-game release first), suite reads `suite-v*` | L4 | S | installed per-game build sees no suite release; suite sees only its own | Done |
| L7 | Docs, READMEs, release notes | L6 | S | a player's path from the README on a clean PC and Android | Done |

### Phase 3: PR #56 pieces (closes ST #26)

All engine pieces land once in the engine and reach both games; each is a PR into the engine (or the ST game) cut
from jeremie84tr's branch, credited to them (co-author or their own PRs, as they prefer).

| # | Item | Depends on | Size | Test |
|---|---|---|---|---|
| 3.1 | 56b macOS (Intel fibers, dylib link; arm64 already in) + a macOS CI job | Phase 2 | S | CI macOS build of both games; intro and title on an Apple Silicon and an Intel Mac (contributors) |
| 3.2 | 56c microphone (square-wave blow, sample input, `NTR_MIC_DEBUG`) | Phase 2 | S | ST: Spirit Flute, duet; PH: every blow (candles, dust, Wind Temple); phone: the Blow button |
| 3.3 | 56a `vblank_wake_lead` + EU dump with decrypted secure area | Phase 2 | S | ST EU full speed (30 steps/s); ST USA and PH USA/EU: no change in pacing (`--perf-log` 1% low, a long play script, audio sync) |
| 3.4 | 56d smooth 3D v2 (60 fps + Free + VSync + pacing) as the interpolation base (2.4) | 3.3 | XL | `test_gx`, `test_gx_jitter` in CI; both games: the maintainer's interpolation metrics (scenes smoothed, matrices that jump, cost) and 1% low on PC and a mid phone; Free at 120/144 Hz on PC. **Closes ST #26** |
| 3.5 | 56e smooth camera cuts, **default Off** | 3.4 | M | ST and PH cutscenes and room changes; fades stay cuts |
| 3.6 | 56g two-screen 3D on one screen, title screen steady | 3.4 | M | ST opening, Tower of Spirits; PH title and shops (two-screen scenes) unchanged |
| 3.7 | 56i Warp fixes and widescreen HUD tweaks | Phase 2 (2.2) | M | ST castle from the train, Whirlwind; PH Warp scenes |
| 3.8 | 56f cinema bars and DOF, **default Off**, OpenGL-only DOF hidden where not available (GLES, Compute) | 3.4 | L | both games' cutscenes; cost per frame; phone: bars work, DOF hidden |
| 3.9 | 56h free camera (PC numpad; phone: none, documented) and 56m (mute when unfocused as a setting, default off; debug tools) | 3.4 | S | PC |
| 3.10 | ST game: 56j train controls (EU rev 0; USA/EU1 addresses as follow-up issue, option hidden for them), 56l cutscene launcher (debug, EU rev 0 only) | Phase 2 | S | ST EU on the train with an Xbox and a Nintendo-layout pad; Android switch |
| 3.11 | 56k voice acting: engine mixer hook + ST matcher (`st_voice`); PH can use it later | 3.4 | M | ST prologue with a pack in the data folder; no pack = no change; `check_no_game_data.py` |
| 3.12 | Android parity for every menu entry added by 3.4-3.11 (`GameMenu` in `engine/android/`, configured per game via `GameConfig`) | each item | M | phone menu shows each setting, saved and applied |
| 3.13 | **One ROM for players: a clean dump, no patches** (decided 2026-12-04; USA first). A clean USA dump (`1f0921b5...`) already plays with the D-pad patch's controls as hooks and with Button actions' pointer; today a D-pad or D-pad + QoL patched ROM turns Button actions (and the pointer) off. (a) Port the rest of d0k3's DPAD & QoL v0.9c changes as hooks on the clean ROM, each its own setting (the train overdrive already is); (b) a patched ROM still plays, with Button actions and the pointer on too (the hooks take over from the patch's own D-pad code), and the launcher offers to switch to the clean dump (save states move with Migrate); (c) README, ROM help and the launcher's ROM screen ask for one thing: a clean dump; patches no longer needed. Same for PH (it already needs no patch) and Europe after USA | 3.10 | M | clean USA dump: controls, pointer in menus / talk / map / train, every QoL change with its setting; the patched dumps still build and play with the pointer; a state made on a patched ROM continues on the clean one |

Done when: ST #26 closed; every option of #56 is in both games (where it applies) on PC and phone, defaults as before.

### Phase 4: PH #39 PC UI, in both games, with Android parity

Vizpok is asked (as in the 2026-11-30 comment) for small PRs, now against the engine. Engine fixes first.

**The maintainer's requirement (2026-12-02, also in PH #65): Vizpok's interface comes in as an option, a
Classic / Enhanced switch.**

- **Classic**: today's layout and controls, unchanged. **The default**, for new and existing players.
- **Enhanced**: Vizpok's dynamic screens (the layout follows the scene), right-click swaps the screens, the mouse kept
  inside the touch screen while playing.
- One setting (`interface=classic|enhanced` in each game's `settings.ini`), shown in the PC launcher, the in-game menu
  and the Android menu; switchable any time, applied at once, saved per game (so PH can be Enhanced while ST stays
  Classic).
- Fixes that do not change the layout or the controls apply in **both** modes: the 60 fps pairing fixes (texture drift,
  glitches), the widescreen fixes (touch offset, pause veil, bars, door circle), Europe HD text, VSync, sound fade,
  atomic writes.
- The rest of #39 (game pause on Esc, autosaves, controls page, frames, showcase, translations) are settings of their
  own, available in both modes, each with today's behaviour as its default. Whether some of them should also come with
  Enhanced is the maintainer's call (decision D5).

**Both games (the maintainer, 2026-12-02, PH #65):** #39 was made for Phantom Hourglass; every piece is ported to
Spirit Tracks too and must work there, in Classic and Enhanced, on PC and Android, with ST's own screens checked: the
train, the Spirit Flute, the map, the Tower of Spirits. Most pieces are engine code (they reach ST with the shared
engine) but are tuned on PH's scenes; ST's differ (the train's two screens and lever, the flute's pipes on the touch
screen, the Tower's two-screen rooms, the map drawn on the touch screen), so each piece gets ST's own tests, and the
PH-only parts (the showcase's items, the Spanish achievement names) get ST equivalents.

Classic must stay byte-for-byte today's behaviour: every Enhanced change is behind the setting, and the Classic play
scripts (G6) are compared with screenshots from before Phase 4.

| # | Item | Mode | Depends on | Size | Test |
|---|---|---|---|---|---|
| 4.0 | The Classic / Enhanced setting itself: `interface=` per game, in the PC launcher, the in-game menu and the Android menu; read live by layout and input | switch | Phase 2 (2.4), 2.7 | S | toggle at any time in a game and in the launcher, PC and Pixel 8; saved per game; Classic play scripts identical to before Phase 4 |
| 4.1 | 39a pairing fixes ported onto 3.4's matcher, one commit per fix, each with its test | both | 3.4 | L | `test_gx` + `gx_pairs` scenes; PH walk metrics (scenes smoothed, matrices that jump); ST train; cost per frame and 1% low (the -14% headroom must not come back) |
| 4.2 | 39b widescreen squeeze (touches, culling, 2D) + pause veil, bars, door circle | both | Phase 2 (2.2), 3.7 | M | PH and ST widescreen: touch accuracy, cutscenes, doors, the pause veil (seen on the 4:3 middle only, Pixel 8, 2026-12-02); phone 16:9 and 21:9 |
| 4.3 | 39c PH Europe hooks and HD text spacing | both | Phase 2 | S | PH EU: HD text, camera; USA unchanged |
| 4.4 | 39f VSync (one setting with 3.4's), sound fade, atomic writes | both | 3.4 | S | tearing; settings file survives a kill |
| 4.5 | 39g game pause on Esc; autosaves (setting, default off, slot limit) + Android (pause on the back key already; autosave toggle) | both (own settings) | Phase 2 | M | both games; phone |
| 4.6 | 39d dynamic screens + right-click swap (PC); Android: the same auto layout | **Enhanced** | 4.0, 4.2 | M | Enhanced: PH sea/map/menus, ST train/map, phone portrait and landscape; Classic: unchanged; dual display untouched in both |
| 4.7 | 39e mouse edge (PC); stick/stylus turns | **Enhanced** (mouse edge); both (turns) | 4.0 | S | Enhanced: the pointer stays in the touch screen while playing; Classic: free as today |
| 4.8 | 39h controls page (PC) and Android's pad editor kept in step (same `button_map` data) | both (own page) | Phase 2 | L | rebind keyboard, mouse, gamepad; phone pad editor reads the same map |
| 4.9 | 39i frames and console shader (PC + Android: the same frame choice on the phone's spare space) | both (own setting, default none) | 4.6 | L | cost measured (suspect for the 1% low drop); phone |
| 4.10 | 39j showcase (PH game feature; ST equivalent in 4.11), 39k translations as an engine string table (`tr`), Spanish first | both (own settings) | 4.8 | M | PH showcase from a save; Spanish menus PC and phone; achievements in Spanish |
| 4.11 | **Spirit Tracks: every piece of 4.0-4.10 ported and checked**: dynamic screens tuned on ST's scenes (the train with its lever and horn cord, the Spirit Flute, the map, the Tower of Spirits' two-screen rooms, cutscenes), mouse edge and right-click swap on ST's touch screens, widescreen fixes on ST's HUD and letterbox, the 60 fps fixes on the train and in the Tower, a showcase of ST's own progress (from the ROM and the save), ST's menus in Spanish | both modes | 4.0-4.10 | L | the same test list as PH, both modes, PC and Pixel 8 (Moto G when agreed): the train (lever, cord, cannon), the Spirit Flute (pipes, blowing), the map (drawing routes), the Tower of Spirits (two-screen rooms, Phantom Zelda), a cutscene; Classic unchanged against screenshots from before Phase 4 |
| 4.12 | **PC launcher with a controller** (found 2026-12-04 testing 1.8): the launcher's menu works with the mouse, but with an 8BitDo Ultimate 2C (XInput) the D-pad did nothing there, though the code handles D-pad, A/Start, B, Back, LB/RB (`pc_launcher.cpp`); in the game the pad works. Find why (focus not shown or not moving; pad opened before the window; SDL RawInput vs XInput), add left-stick navigation and a visible focus/pointer that the pad drives, in both games | both | none | S | launcher on PC with an XInput pad and a DualSense: every item reachable and usable with D-pad and stick, A selects, B backs out; mouse unchanged |

Done when: every #39 piece is in, in both games, each on PC and phone (or marked "PC only" with a reason in the menu
docs), and both games pass the same tests; Classic is unchanged and the default; Enhanced switches on and off at any time, per game; the 1% low and headroom are within
noise of today's in both modes.

### Phase 5: graphics extras

| # | Item | Depends on | Size | Test |
|---|---|---|---|---|
| 5.1 | Upscaler pass in the presenter: AMD FSR 1 (EASU + RCAS, MIT) on PC and GLES; Snapdragon GSR on Adreno (one pass, same slot) | Phase 2 (2.4) | M | PC and Adreno/Mali phones: picture, cost per frame; off by default |
| 5.2 | Texture filters for ST #25: xBRZ / HQnx on 2D layers and 3D textures (melonDS texture cache hook, scaled on upload) | Phase 2 | L | ST and PH: text, sprites, 3D textures; cost and memory on a phone; **closes ST #25** |
| 5.3 | Lossless Scaling detection, ST #27: find why it misses the window (borderless vs exclusive, swap chain); offer a "windowed fullscreen" mode it accepts; document | Phase 2 | S | Windows with Lossless Scaling; **closes ST #27** |
| 5.4 | Android Frame Pacing (Swappy) for the GLES swap, with Free mode's own clock | 3.4 | M | phone pacing log (`tools/display_report.py`), 60/90/120 Hz screens |
| 5.5 | **Software renderer flicker and crash on Android** (found 2026-12-04 while testing 1.7). Crash: ST slot 1 on the Pixel 8, software renderer, about 25 s in, with both melonDS 906e9eb and 8818c4f: SIGSEGV, a null read (fault addr 0x2c) in `SoftRenderer3D::RenderPolygonScanline` on the render thread (`RenderThreadFunc` -> `RenderPolygons`); the Moto G and the PC ran the same state without it. Probably the same race as the flicker. Flicker: in single frames the 3D layer is cut off below a moving scanline and shows the clear colour (light blue); 2D layers are fine. About 60-70 one-frame flashes in 5 s on the Pixel 8 (PH, 2x wide). Same with melonDS 906e9eb and master 8818c4f, so not from the update; Compute does not do it. Likely a frame shown before the software 3D renderer finished its lines (thread sync / buffer swap). Check ST and PC too | none | S-M | 5 s screen recording on the Pixel 8, software renderer, PH and ST: no one-frame flashes; ST slot 1 on software runs a minute without a crash (Pixel 8); Compute and OpenGL unchanged |

### Phase 6: without melonDS (after 1.0.0)

Decided 2026-12-03, as a long-term phase. The recompiler turns the game's ARM9 code into native code; everything else
the DS does still comes from melonDS (`third_party/melonDS`, all of `NDS.cpp`): the ARM7 (Nintendo's sound, touch and
firmware code, run by melonDS's interpreter), the sound chip, the 2D and 3D graphics, DMA, timers, interrupts, the
cartridge, the clock and the save chip, plus parts neither game uses (DSi, Wi-Fi, GBA slot, Action Replay, the DSi
DSP). Phase 6 replaces it piece by piece, in the shared engine (so after Phase 2), with melonDS kept as the reference
the new pieces are compared with. It gives real widescreen and high resolutions without patching melonDS, a simpler
base for Phase 5's upscalers and filters, smaller and faster builds, and no melonDS patches to carry over updates. It
does not change the licence (everything is GPL-3.0).

| # | Item | Depends on | Size | Test |
|---|---|---|---|---|
| 6.1 | Drop what neither game uses from the build: DSi (`DSi*.cpp`, NAND, camera, NDMA), Wi-Fi, GBA slot, Action Replay, the DSi DSP (`teakra`, `DSP_HLE`), homebrew/R4/SD cartridge types | Phase 2 (2.2) | M | build size and compile time before and after; play scripts unchanged; test count unchanged |
| 6.2 | Reference build: a test build that keeps melonDS for everything, and a comparison harness: frames from the play scripts (G6) and the sound output, new pieces against it | 6.1 | M | a deliberate one-pixel change in a renderer, and one in the mixer, are caught |
| 6.3 | The simple hardware natively: DMA, timers, interrupts, cartridge reads, clock, save chip, SPI (touch screen, firmware settings) | 6.2 | L | frames identical to the reference; saves from today's builds load, and the other way round |
| 6.4 | The ARM7: recompiled with the same recompiler (its binary is in every ROM), or its commands from the ARM9 handled directly (high-level) | 6.3 | XL | sound, touch, microphone (every blow in PH), clock in both games and every region, against the reference |
| 6.5 | Sound: an own mixer driven by the sound commands, replacing melonDS's SPU | 6.4 | L | sound against the reference (within tolerance); latency on the Pixel 8 |
| 6.6 | 2D renderer: background layers, sprites, rotation and scaling, windows, blending; OpenGL and GLES; replaces `GPU2D` | 6.3 | XL | every screen of both games identical to the reference at native resolution; the widescreen modes |
| 6.7 | 3D renderer: built on the runtime's geometry-engine hooks (`gx_hook`, `gx_stream`); OpenGL and GLES; replaces `GPU3D` and the texture cache; Phase 3's interpolation and Phase 5's filters on top | 6.6 | XL | 3D scenes identical to the reference at 1x, then at higher resolutions; cost per frame and 1% low on PC, the Pixel 8 and the Moto G; interpolation as before |
| 6.8 | melonDS out of the release builds (kept only in the reference build) | 6.5, 6.7 | M | the full matrix (S4); release size |

Done when: no release build links melonDS, and the reference build still runs in CI for comparisons. Each piece ships
as a normal 1.x release (minor version, both games); 2.0.0 when melonDS leaves the release builds (6.8).

### Version 1.0.0: when the plan is done

Decided 2026-12-03. When Phases 1 to 5 are done (Phase 6 comes after), both games are released as **1.0.0**, together: `ph-v1.0.0` and
`st-v1.0.0` in the combined repository (plain `v1.0.0` in each repository if the move has not happened yet). It is
the first release where a player brings a plain dump and gets every feature, in both games, from one engine.

Why 1.0.0, and not a reset or a bigger number:

- **Not a reset to 0.1.0.** PH's tags already run from `v0.1.0` to `v0.4.7` and ST's up to `v0.5.7`: the same names again
  would clash with old tags and confuse players and bug reports, which go by the version the launcher shows. (The
  Android update check would still install it: it compares the release's `versionCode:` line, which counts minutes
  since 2026-01-01, not the name. The PC build has no update check.)
- **Not 6.0.0 or similar.** 1.0.0 is above both games' last release, and 0.x to 1.0 says what changed: the first
  complete release. A bigger number says nothing more.
- **One line for both games.** From 1.0.0 on, an engine change that ships in both games bumps the minor version of
  both together (1.1.0); a fix that touches one game bumps that game's patch version only (`ph-v1.1.1`). The suite
  launcher keeps its own `suite-v*` line (Phase 2L).

Until then, each game keeps counting up from its last release:

- **A phase, or a large piece of one, ships:** the minor version goes up (PH 0.4.7 -> 0.5.0, ST 0.5.7 -> 0.6.0).
- **Fixes and small changes:** the patch version goes up, as today (0.5.0 -> 0.5.1).
- **Engine changes that both games get** are released in both at the same time, though their numbers differ until
  1.0.0.
- **Every release PR** also sets `project(... VERSION ...)` in the game's `CMakeLists.txt` to the new number, so a
  local build shows the same version as the Release (CI builds already take it from the tag).

The 1.0.0 release PR (asked first, like every release):

| Step | Check |
|---|---|
| `project(... VERSION 1.0.0 ...)` in the top-level `CMakeLists.txt` (each game's, or the one top-level file after the move): today PH says 0.1.0 and ST 0.2.0, so a local build shows an old version | a local build's launcher says v1.0.0 |
| CI already takes the exe's, the AppImage's and the APK's version from the tag (`PH_VERSION` / `ST_VERSION`, versionName) | the Release's exe, AppImage and APK all say 1.0.0 |
| Test build first (G11): a `fastcc-*`-style build of each game handed to testers | their reports fixed or ticketed |
| Update path: a phone on the last 0.x release of each game (S0 or later) | it is offered 1.0.0 and installs it over the top, saves and settings kept (Pixel 8) |
| Release notes: what 1.0.0 brings, per game, and that the ROM needs nothing but a plain dump | read before publishing |

---

### Follow-ups after the unified merge (2026-12-04)

Queued once PR #59 (the unified repository) is merged. Each on its own branch and PR, through CI.

| # | Item | Branch | Size | Test |
|---|---|---|---|---|
| F1 | **PH title flicker (two-screen 3D in widescreen).** Widescreen with the OpenGL or Compute renderer: PH's title (the seagulls) drew its 3D on both screens on alternate frames and the wide picture changed framing every frame (PC and Moto G; on v0.4.7, 2.2, `main` and the unified build; ST does not). Port of ST's two-screen 3D hold into PH's `main.cpp` draw(): `last_wide_layer_` / `dual_run_` / `dual_still_` / `dual_3d_`, `gl_->hold_wide(frame)`, held layers, `wide_layer` 2 (both screens wide) for the layout and touch, minimap hidden, HUD moves only on engine A's screen, and `ph::set_dual_screen_3d` (engine B's HD text not shown). ST's `ffcc_join_screens` (projection fix for its split tall view) left off unless a recording shows PH needs it | `ph-title-flicker` | S | CI; PC `test-scripts/ddrec.py` recording of the title, widescreen on, OpenGL and Compute (no alternate-frame 3D, steady framing); phonetest2 boot recording on the Moto G; widescreen off and Software renderer unchanged |
| F2a | **Developer-only "Jump to": test state library (PH first).** Hidden from players: only with `--dev` (PC) / `dev=1` added by hand to `settings.ini` / the Android intent extra `dev` (no visible setting). The menu's Dev category lists `teststates/*.state` in the data folder (label: the first line of a `.txt` beside it, else the file name) and loads the chosen one. `--load-state <file>` (a path or a name in `teststates/`; Android extra `load_state`) starts from a state, for scripted tests (PC kit, phonetest) | `dev-jump-menu` | S | CI; PC: no row without `--dev`, row and load with it, `--load-state` from a test script; Android `am start --es load_state ...` on the Pixel 8 |
| F2b | **Real warp (first slice done; immediate warp TODO).** Done (`dev-warp`, `ph_warp.cpp`): the Dev category's "Warp to" rows (course from zeldaret/ph `docs/courses.md`, map, entrance; Arm / Cancel) arm a destination, and the next exit Link takes (door, stairs, map edge: `MapBase::FindExit`, hooked, USA ov000 0x0208033C, EUR 0x0208039C) is rewritten to it, so the game's own transition loads the place. The game's course / map are read from `gMapManager` (0x027E0E60, both releases: Course +0 id, +0x1C grid x / y, +0x20 map grid). TODO: an immediate warp without walking (leads: LinkStateCutscene 0x020B3084 USA fills the Exit and starts the exit state; a synthetic exit id answered by the hook), exits not using FindExit (sea routes, scripted changes), a per-course list of valid maps / entrances (from `Map/courselist.clb` / each course's data), ST. Marked testing only | `dev-warp` | M | warp to each course from a save; no crash or soft-lock; EUR (hook new there) |
| F2c | **Test toggles (TODO).** All items, full hearts, invincible, story-progress flags (so a jump does not soft-lock) | after F2b | M | each toggle on a test state; off by default and never saved for players |
| F2d | **`--warp <course> [map] [entrance]` CLI (done with the F2b slice).** Course id or internal name; arms the warp at start (the first exit leads there); no `--dev` needed. TODO: with the immediate warp, so the PC test kit and phonetest can visit every area unattended | `dev-warp` | S | a kit run that visits every dungeon, island and boss |
| F2f | **Developer-only debug rows (same flag).** On the Dev category beside Jump to: Debug overlay Off / On / Pause (live info top left: renderer, scale, wide mode and wide screen, FPS, last frame and game ms, speed, course and map (F2b), ROM code and release, build label; the wide screen outlined), Game speed 1x / 2x / 4x / Max (sound off when not 1x), pause with F10 and frame advance with F7, and Debug save / Debug load (`states/debug.state`), Bug report, Open log. PC menu only for now | `dev-jump-menu` | S | CI; PC with `--dev`: each row and key; without it none show and F10 / F7 do nothing |
| F2g | **Deeper debug (TODO, with F2b-F2d).** Stage/room on the overlay: done in `dev-warp` (course id, name, map; the armed warp). Still TODO: give items, set story flags, a 3D-layer view (each 3D layer / screen tinted), the overlay and speed on Android's menu, perf-log graphs | after F2b | M | per item |
| F2e | **ST and the Android menu.** The same library row in ST's menu and on Android's shared in-game menu (`GameMenu`), hidden the same way | after F2a | S | as F2a, both games, both platforms |
| F3 | **Clean up `check_no_game_data.py` full-tree scan on large screenshots.** `games/ph/docs/images/phone-16x9-compute-4x.png` and `phone-21x9-compute-4x.png` exceed 1024 KiB and fail full-tree runs (while `--staged` passes). Compress under 1 MiB or allowlist them | - | S | `python3 engine/tools/check_no_game_data.py` exits 0 on the whole repo |
| F4 | **Default on-device Android testing to `clang` (`--device-clang`).** Fetch once with `engine/tools/ondevice/fetch_termux_clang.py` and keep TinyCC as fallback only so device tests exercise `OptimizeService` + `GameOptimizer` at full speed | 2.7 | S | device test builds use clang `-O2` by default |
| F5 | **Eliminate AGP Java 8 deprecation warnings on JDK 21.** Set Java 11 `compileOptions` in `engine/android/build.gradle` and `app-common.gradle` (compatible with `minSdk 26` and CI JDK 17) | 2.7 | S | `:engine:compileDebugJavaWithJavac` builds without source/target 8 warnings on JDK 17 and JDK 21 |
| F6 | **Unify Android Gradle wrapper under a top-level `android/settings.gradle`.** Optional prep for Phase 2L `:suite`, replacing the duplicate Gradle wrappers in `games/{ph,st}/android/` | 2.7 | S | `:ph`, `:st`, and `:engine` build from one root Gradle project |
| F7 | **Contributor testing guide (`CONTRIBUTING.md` / README note + optional PR CI workflow).** Document that for changes touching `engine/android/` or shared engine code, contributors should run all three fast local suites (plus a real-device `clang` build when touching UI, JNI, or the build pipeline): `./android/gradlew -p android :engine:testDebugUnitTest` (15 Android JVM tests), `python -m unittest discover -s ../../engine/scripts/tests` from `games/ph` or `games/st` (82 `ntrbuild` + game-neutrality tests), and C++ `ctest` when touching C++ code. Wire these fast suites into an automatic `pull_request` CI workflow when ready | 2.7 | S | doc added and all three fast suites + `check_no_game_data.py` pass on PRs |

## 5. Recommended order and first step

1. Phase 1 (build system), because every later step builds with it: 1.1 -> 1.6.
2. Phase 2 (shared engine), before any of #56 or #39 lands, so their engine code is written once. Items 2.1-2.4 and
   2.7 can start now; 2.5, 2.6 and 2.8 are option B's stages S2-S4 (3.3; direction set 2026-12-02), all on the
   integration branch; the admin stages A1-A6 wait for the maintainer's OK, one at a time.
3. Phase 2L (universal launcher), after Phase 2; it can run beside Phase 3, and should land before Phase 4.
4. Phase 3 (#56), with item 3.4 (56d) as the interpolation base.
5. Phase 4 (#39), its matcher fixes ported onto item 3.4.
6. Phase 5 (graphics extras), independent items, any order.
7. Phase 6 (without melonDS), after 1.0.0: 6.1 and 6.2 first, then 6.3 to 6.8 in order.

Phase 2.1 to 2.3 (reconciling the drift in place) touch no file #47 touches and can start in parallel with Phase 1.

**First concrete step:** comment on PH PR #47 asking CyrosX to rebase on `main` (one conflict, `tests/CMakeLists.txt`;
keep the Linux AppImage job and CI unit tests), to keep thin `.ps1` wrappers for one release, and to split it into the
pieces of section 2.1 (A metadata/install first), and mention that the CLI will move to `engine/build` in both games (so `game.json`
driven, not `ph`-named). In parallel, start item 2.1 on a branch in each repository: ABI 4 runtime/recompiler
reconciliation.
