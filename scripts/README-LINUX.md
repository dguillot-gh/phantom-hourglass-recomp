# Linux build

Use `nix develop`, then follow [the shared build guide](README.md).

```text
python3 scripts/build.py doctor
python3 scripts/build.py build --rom "/path/to/your dump.nds" --tests --game-dir ../games/PhantomHourglass
python3 scripts/build.py play
```

Without Nix install Python 3.12+, CMake 3.28+, Ninja, Git, GCC and SDL3 build dependencies using your distribution.
