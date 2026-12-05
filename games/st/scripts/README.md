# Build tools: Python 3.12+ and CMake 3.28+

Run commands from the repository root. Use `python3` below, or `py -3.12` on Windows.
The CLI uses only the Python standard library. Git, Ninja and a C/C++ toolchain are required.
Windows uses clang-cl, lld-link and the Visual Studio C++ workload/Windows SDK; macOS uses Xcode
Command Line Tools; Linux needs the SDL development dependencies (or `nix develop`).

```text
python3 scripts/build.py doctor
python3 scripts/build.py setup --install --yes
python3 scripts/build.py build --rom "/path/to/your dump.nds" --tests --game-dir ../games/SpiritTracks
python3 scripts/build.py play
python3 scripts/build.py smoke-test
```

`setup` without installation flags only checks tools. System installation is explicit; Linux never runs sudo.
Choose `--preset windows-release`, `linux-release`, or `macos-release` to override host detection.
Windows `release`/`debug` preset aliases remain supported. `--clean` requests a fresh CMake configure,
not recursive deletion. `--jobs N` controls build parallelism; `--generate-only` produces C for Android.
`--gles` also builds the GLES test executable. Logs are in the parent workspace's `logs/` directory.

## CMake owns build configuration

`CMakePresets.json` owns the build directories, test variants and GLES configuration.
`build --tests` selects the host's `-tests` preset. For custom `--preset` names, provide matching
configure/build/test presets; `--tests` enables tests without inventing a custom preset name.
For packaging a test build separately, select that same `--preset ...-tests` or pass `--build-dir`.
CMake exports its resolved build directory under `build/.st-presets/`; Python does not parse
preset inheritance or guess user-defined build directories. Older direct CMake builds can be
used with `--build-dir`, or reconfigured with `-DST_CLI_PRESET=<preset-name>`.
A dry-run for a not-yet-configured preset displays a placeholder, not a guessed build path.

Both CMake and Python read `scripts/game.json`. Direct CMake configuration rejects unsupported
ROM hashes or inconsistent headers. `cmake --install --component LocalGame` verifies the
completed module's build stamp and current ROM/module hashes before copying it.
Fixed on-device LLVM options live in `cmake/cache/`; Python supplies only paths and runs stages.

## ROM metadata and selection

`scripts/game.json` is the source for ROM hashes, descriptions, region aliases, selection priorities and tool
versions. `roms` names each supported dump; `romMetadata` must have the
same keys. No hashes are duplicated in Python code. Metadata is validated before ROM selection.
An explicit `--rom` or `ST_ROM` never silently falls back; a conflicting `--region` fails.
Automatic search checks direct `.nds` children only, sorts by priority then path, and never scans recursively.
`ST_ROMS_DIR` is an OS-path-separator-separated list overriding search directories; `ST_REGION` selects a region.
Europe Revision 1 dumps are recompiled with their own config (`frontend/config/bkip1`): `romMetadata`'s `config`.

## Variants: D-pad + QoL, D-pad, clean, Europe

Bring any supported dump: with no `--variant`, the CLI builds the best version your files allow, trying the builds
below in order (D-pad + QoL when a QoL dump or the patch is there, ..., your clean USA or European dump as it is)
and saying which it built and why not the others. That default build goes to `games/SpiritTracks` and
`SpiritTracks-latest.apk`. The D-pad controls, the analog stick and the train's boost are in every build.

To pick one, `--variant qol|dpad|clean|eur` (or `ST_VARIANT`): it takes only its own ROMs (`variants[].roms` in
`scripts/game.json`), never falls back to another, and has its own game folder and APK name, so several can sit
side by side:

| Variant | ROM | Game folder | APK |
|---|---|---|---|
| `qol` | USA with the D-pad + QoL patch v0.9c | `games/SpiritTracks` | `SpiritTracks-qol-latest.apk` |
| `dpad` | USA with the D-pad patch v0.9c | `games/SpiritTracks-DPad` | `SpiritTracks-dpad-latest.apk` |
| `clean` | USA, unpatched | `games/SpiritTracks-Clean` | `SpiritTracks-clean-latest.apk` |
| `eur` | Europe (Revision 0 or 1, PT-BR) | `games/SpiritTracks-Europe` | `SpiritTracks-eur-latest.apk` |

The patched builds are made from your clean USA dump when no patched dump is found: the CLI applies the patch
(`scripts/ntrbuild/bps.py`, every CRC-32 checked) and keeps the result only if its SHA-1 is the variant's, in
`../work/st-roms/` (never in the repository). Unzip the patch release (`loz_st_dpad_qol-v0.9c`) into the workspace,
`roms/`, or `roms/patches/`. Each variant recompiles different code: switching variant reconfigures the build.

```text
python3 scripts/build.py build --variant clean
python3 scripts/build.py package --variant clean
python3 scripts/build.py android build --variant clean
```

## Packaging and saves

```text
python3 scripts/build.py package --rom "/path/to/your dump.nds" --game-dir ../games/SpiritTracks
python3 scripts/build.py build --runtime-only
python3 scripts/build.py package --public --game-dir ../dist/SpiritTracks
```

CMake installs `Runtime` (program/docs/licenses) separately from ROM-derived `LocalGame`.
Public packages require a runtime-only build and an empty destination. Local packages include your ROM and
must not be redistributed. A successful link records ROM identity and module SHA-256; packaging rejects
stale/unverified modules. Use `--build-dir` with an existing custom build when packaging.
The default game directory is `../games/SpiritTracks` (or `ST_GAME_DIR`).
Existing saves and settings are preserved. `--save PATH` imports explicitly and never replaces a save.
Packages include `play.py`; Windows also gets `PLAY.cmd`.

Smoke tests use new scratch directories and copies of saves, not live game data. They check screenshots
and a save-state round trip. GPU/GLES failures warn by default; `--strict-gpu` makes them fatal.
Use `--gles` to require a GLES test run; build the GLES executable first.

## Android

Install JDK 17 and Android SDK command-line tools first. Set `JAVA_HOME` and `ANDROID_HOME`, or pass `--sdk`.
`android setup --install` requests license acceptance and installs the pinned SDK/NDK packages; it does not
bootstrap Android Studio or Java. Local signing secrets stay in environment variables, never command arguments.

```text
python3 scripts/build.py android setup --install
python3 scripts/build.py build --rom "/path/to/your dump.nds" --generate-only
python3 scripts/build.py android build
python3 scripts/build.py android install --rom "/path/to/your dump.nds" --serial DEVICE_ID
python3 scripts/build.py android build --shell
```

Normal APKs contain ROM-derived code and are private. Shell APKs contain no game code and build from an imported ROM
on the phone. `--sdl-source`, `--generated-dir`, `--device-clang`, `--apk-dir` and `--cmake-version` override paths.
APK outputs are in `../apks/`; use `--apk` to install a specific file. Installation requires exactly one authorized
device unless `--serial`/`ANDROID_SERIAL` is set. Existing phone saves are never replaced. `--no-game` installs only the APK.
`ST_KEYSTORE`, `ST_KEYSTORE_PASSWORD`, `ST_KEY_ALIAS`, `ST_KEY_PASSWORD` configure stable signing.
`ST_TOOLS_CACHE` sets shared SDK/JDK/Gradle cache storage. `--gradle-property NAME=VALUE` passes non-secret settings.
For on-device testing, fetch phone clang once (`python3 ../../engine/tools/ondevice/fetch_termux_clang.py <dir>`) and pass
`--device-clang <dir>` so the shell APK builds with `clang -O2` instead of falling back to TinyCC.
Run the shared Android engine JVM unit tests with `./android/gradlew -p android --no-daemon :engine:testDebugUnitTest`
(or `gradlew.bat` on Windows).

## CI and on-device LLVM

`python3 scripts/build.py ci --rom PATH` generates C and builds a private Android APK. Upload is opt-in with
`--release-repo OWNER/PRIVATE_REPO`; the CLI verifies that the repository is private before uploading.
Pruning old `st-*` releases is separately opt-in via `--prune --keep N`.
`--ci-properties` reads `ST_GRADLE_ARGS` for existing CI version/signing configuration.
`python3 scripts/build.py device-llvm OUTPUT --work WORKDIR --jobs N` replaces the on-device LLVM shell build.
An optional `--sha256` verifies the downloaded archive.

## Tests and dry runs

```text
python3 -m unittest discover -s scripts/tests -v
cmake --workflow --preset tools-check
# Or individually: cmake --preset tools-check; cmake --build --preset tools-check;
# ctest --preset tools-check (includes the Python tests, no separate duplicate run).
python3 scripts/build.py build --runtime-only --dry-run
```

Every command accepts `--dry-run`: no external commands, downloads, logs or filesystem mutations.
Read-only validation still applies (for example an explicitly selected ROM must exist).
Integration tests compile small synthetic C targets using the real install rules, without a game ROM.
Windows/Android/device-LLVM end-to-end builds still need validation on their target environments.

## Migration status

Project-owned PowerShell and shell build entry points have been removed. Use this CLI on all hosts.
Android still uses Gradle through its Java wrapper; no shell wrapper is required by the CLI.
Target-platform end-to-end validation (Windows runtime, Android APK/device and full LLVM cross-build)
remains separate from the ROM-free tests.

## Scope and validation boundaries

This migration unifies build entry points; it does not claim measured first-build speedups
or a toolchain-free first launch. Unity batching, cached toolchain provisioning, a graphical
Windows setup application and CPack integration are separate follow-up work.
A ROM-free runtime package alone cannot produce the ROM-derived game module.

Public CI uses ROM-free tests and synthetic fixtures on Linux, macOS and Windows.
The Windows jobs do not require a maintainer-owned Windows machine, but they do not
replace a full local Windows game-build and gameplay test. Actual ROMs, generated game
code, compiled game modules and game-containing APKs must remain out of public artifacts.
Real-ROM validation is performed locally and reported separately from the synthetic tests.

## Build-time baseline

`tools/measure_game_build.py` measures a first build. This migration does not claim faster first builds.
