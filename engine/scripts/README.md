# The build CLI (ntrbuild)

One CLI builds every game of Phantom Tracks: cross-platform, standard library only, Python 3.12+. It reads the game's
names, ROM hashes and variants from that game's `scripts/game.json`; nothing about a game is in the code
(`tests/test_game_neutral.py` checks it).

Run it through the game's own entry point, which sets `NTR_GAME_DIR` to the game's folder:

```text
python3 games/ph/scripts/build.py build --rom "/path/to/your dump.nds" --tests
python3 games/st/scripts/build.py build --rom "/path/to/your dump.nds" --tests
```

Each game's `scripts/README.md` describes its commands, variants and packaging. The CLI's own tests run for one game
at a time (`NTR_GAME_DIR=games/ph python3 -m unittest discover -s engine/scripts/tests`); CMake's `build_scripts` test
does that for the game it builds.
