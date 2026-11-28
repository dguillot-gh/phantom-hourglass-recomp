#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
REPO=$(cd -- "$SCRIPT_DIR/.." && pwd)
ROOT=$(cd -- "$REPO/.." && pwd)
BUILD_DIR="$REPO/build/macos-release"
GAME_DIR="${PH_GAME_DIR:-$ROOT/games/PhantomHourglass}"

ROM_PATH="${1:?Path to .nds ROM: ./scripts/build-macos.sh /path/to/rom.nds}"
ROM_PATH=$(cd -- "$(dirname -- "$ROM_PATH")" && pwd)/$(basename -- "$ROM_PATH")

# 1. SHA-1 check (macOS-compatible)
ROM_HASH=$(shasum -a 1 "$ROM_PATH" | awk '{print $1}')
case "$ROM_HASH" in
  4c8f52dd719918bbcd46e73a8bae8628139c1b85|7e0d26d143992f1eee182b24f1abb9e7f038eacf|8915d99da2dd99bd2c05bc7a79fd2660a5e8ce5e)
    ROM_CODE="azee" ;;
  02be55db55cf254bd064d2b3eb368b92a5b4156d|8e3bbda6056c47f06fecf1a06d9f144a19283d88)
    ROM_CODE="azep" ;;
  *)
    echo "ERROR: Unknown ROM hash ($ROM_HASH)" >&2; exit 1 ;;
esac

# 2. Load submodules
if [[ ! -f "$REPO/third_party/melonDS/src/NDS.cpp" ]]; then
  git -C "$REPO" submodule update --init --depth 1
fi

# 3. Configure CMake for macOS & build
cmake -S "$REPO" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DPH_ROM="$ROM_PATH"

cmake --build "$BUILD_DIR" --parallel "$(sysctl -n hw.ncpu)"

# 4. Copy files
EXE="$BUILD_DIR/frontend/PhantomHourglass"
LIB="$BUILD_DIR/frontend/libph_game.so"

mkdir -p "$GAME_DIR/rom" "$GAME_DIR/data/saves"
cp -f "$EXE" "$GAME_DIR/"
cp -f "$LIB" "$GAME_DIR/libph_game.dylib"
cp -f "$ROM_PATH" "$GAME_DIR/rom/$ROM_CODE.nds"
: > "$GAME_DIR/portable.txt"

cat > "$GAME_DIR/play.sh" <<EOF
#!/bin/sh
cd "\$(dirname "\$0")" || exit 1
exec ./PhantomHourglass "rom/${ROM_CODE}.nds" "\$@"
EOF
chmod +x "$GAME_DIR/play.sh"
echo "FINISHED: Start the game using $GAME_DIR/play.sh"
