# Phantom Tracks

Native ports of the two Nintendo DS Zelda games, **The Legend of Zelda: Phantom Hourglass** and **The Legend of
Zelda: Spirit Tracks**, to Windows and Android (Linux: a test build), on one shared engine. Each game's ARM9 code is
statically recompiled to C and compiled ahead of time instead of emulated; the rest of the DS comes from
[melonDS](https://github.com/melonDS-emu/melonDS).

> **No game data is included.** Each game is built from your own dump, on your own PC or phone. The downloads contain
> only the program. If you build a game yourself, please don't share what you make: that game folder and APK contain
> the game.

## The games

| Game / App | Folder | Program | Android app |
|---|---|---|---|
| **Phantom Tracks** (Universal Suite) | [`suite`](suite/README.md) | `PhantomTracks.exe` / `.AppImage` | `PhantomTracks.apk` |
| Phantom Hourglass (standalone) | [`games/ph`](games/ph/README.md) | `PhantomHourglass.exe` | `PhantomHourglass.apk` |
| Spirit Tracks (standalone) | [`games/st`](games/st/README.md) | `SpiritTracks.exe` | `SpiritTracks.apk` |

The **Phantom Tracks** suite runs both games from one launcher while keeping each game optional, its saves/states isolated under `games/ph/` and `games/st/`, and its runtime in a separate process. Standalone per-game builds remain supported.

## The repository

```
engine/        what both games share: the runtime, the recompiler, melonDS and the other third-party code, the
               program's shared frontend files (renderer, menu, input, launcher), the shared Android :engine
               library module (engine/android/), the build CLI, tools and tests
games/ph/      Phantom Hourglass: its game.json, recompiler configs, game code (ph_*), thin Android app (:app), tests, docs
games/st/      Spirit Tracks: the same for Spirit Tracks (st_*)
suite/         Phantom Tracks universal launcher (PC & Android), bundling both games optionally with isolated data
docs/          the plan that brought the two projects together (ENGINE-PLAN.md)
```

Build a game from its folder (the engine comes along):

```text
python3 games/ph/scripts/build.py build --rom "/path/to/your dump.nds" --tests
python3 games/st/scripts/build.py build --rom "/path/to/your dump.nds" --tests
```

or with CMake directly: `cmake --preset release` in `games/ph` or `games/st`.

## License

GPL-3.0 ([LICENSE](LICENSE)). Each game's NOTICE.md lists the third-party code and where its parts came from.
