#!/usr/bin/env bash
# build-macos.sh -- build Phantom Hourglass from your own ROM on macOS.
#
# Usage:  ./scripts/build-macos.sh --rom /path/to/your-dump.nds
#         (needs Xcode Command Line Tools, CMake >= 3.28, Ninja; SDL3 is fetched by CMake)
#
# Options: --rom PATH --region usa|eur --jobs N --game-dir DIR --tests --clean --dry-run --help
# Environment: PH_ROM, PH_REGION, PH_ROMS_DIR, PH_GAME_DIR.
set -euo pipefail

abs_path() {
  local target="$1"
  if [[ -d "$target" ]]; then
    (cd -- "$target" && pwd)
  else
    printf '%s/%s\n' "$(cd -- "$(dirname -- "$target")" && pwd)" "$(basename -- "$target")"
  fi
}

SCRIPT_DIR=$(abs_path "$(dirname -- "${BASH_SOURCE[0]}")")
REPO=$(abs_path "$SCRIPT_DIR/..")
ROOT=$(abs_path "$REPO/..")
BUILD_DIR="$REPO/build/macos-release"
GAME_DIR="${PH_GAME_DIR:-$ROOT/games/PhantomHourglass}"

rom_arg="${PH_ROM:-}"
region="${PH_REGION:-}"
jobs=""
game_dir_arg=""
tests=0
clean=0
dry_run=0

usage() {
  sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'
  exit 0
}
step() { printf '\033[36m[build-macos] %s\033[0m\n' "$*"; }
fail() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
run() {
  if (( dry_run )); then printf '[dry-run]'; printf ' %q' "$@"; printf '\n'; return 0; fi
  step "$*"
  "$@"
}

while (( $# )); do
  case "$1" in
    --rom)        rom_arg="${2:?--rom needs a path}"; shift 2 ;;
    --region)     region="${2:?--region needs usa or eur}"; shift 2 ;;
    --jobs|-j)    jobs="${2:?--jobs needs a number}"; shift 2 ;;
    --game-dir)   game_dir_arg="${2:?--game-dir needs a path}"; shift 2 ;;
    --tests)      tests=1; shift ;;
    --clean)      clean=1; shift ;;
    --dry-run)    dry_run=1; shift ;;
    -h|--help)    usage ;;
    -*)           fail "unknown option: $1 (try --help)" ;;
    *)            rom_arg="$1"; shift ;; # erlaubt auch direktes ./build-macos.sh /pfad/rom.nds
  esac
done
[[ -n "$game_dir_arg" ]] && GAME_DIR="$game_dir_arg"

# Bash 3.2 compatible lookup (code|name|score)
rom_info() {
  case "$1" in
    4c8f52dd719918bbcd46e73a8bae8628139c1b85) echo "azee|USA (clean)|4" ;;
    106ea240a9247d36dda67336439667898abbb98e) echo "azee|USA (PT-BR)|4" ;;
    7e0d26d143992f1eee182b24f1abb9e7f038eacf) echo "azee|USA (D-pad patch)|2" ;;
    2e61c66d449c64e4d79a4b8694712803f45878c1) echo "azee|USA (D-pad patch PT-BR)|2" ;;
    8915d99da2dd99bd2c05bc7a79fd2660a5e8ce5e) echo "azee|USA (Button controls patch)|2" ;;
    02be55db55cf254bd064d2b3eb368b92a5b4156d) echo "azep|Europe (clean)|3" ;;
    8e3bbda6056c47f06fecf1a06d9f144a19283d88) echo "azep|Europe (D-pad patch)|1" ;;
    *) return 1 ;;
  esac
}

want_code=""
region_lc=$(printf '%s' "$region" | tr '[:upper:]' '[:lower:]')
case "$region_lc" in
  ''|auto) ;;
  usa|us|azee) want_code=azee ;;
  eur|eu|europe|azep) want_code=azep ;;
  *) fail "unknown --region '$region' (expected usa or eur)" ;;
esac

hash_of() { shasum -a 1 -- "$1" | awk '{print $1}'; }

find_rom() {
  local candidates=() dirs=() best="" best_code="" best_name="" best_score=-1 c candidate_hash info code name score
  if [[ -n "$rom_arg" ]]; then
    [[ -f "$rom_arg" ]] || fail "ROM not found: $rom_arg"
    candidates+=("$rom_arg")
  else
    IFS=: read -ra dirs <<< "${PH_ROMS_DIR:-$REPO/roms:$ROOT/roms:$ROOT/roms/The_Legend_of_Zelda_Phantom_Hourglass_USA_DPAD-Patch}"
    for dir in "${dirs[@]}"; do
      [[ -d "$dir" ]] || continue
      while IFS= read -r -d '' c; do candidates+=("$c"); done < <(find "$dir" -maxdepth 1 -type f -iname '*.nds' -print0 2>/dev/null)
    done
    (( ${#candidates[@]} )) || fail "no .nds files found in: ${dirs[*]} (pass --rom PATH or set PH_ROM)"
  fi

  for c in "${candidates[@]}"; do
    candidate_hash=$(hash_of "$c")
    info=$(rom_info "$candidate_hash") || continue
    IFS='|' read -r code name score <<< "$info"
    [[ -z "$want_code" || "$code" == "$want_code" ]] || continue
    if (( score > best_score )); then
      best="$c"
      best_code="$code"
      best_name="$name"
      best_score="$score"
    fi
  done

  [[ -n "$best" ]] || fail "no supported Phantom Hourglass ROM${want_code:+ for region $want_code} found (checked ${#candidates[@]} file(s))"
  ROM_PATH=$(abs_path "$best")
  ROM_CODE_OUT="$best_code"
  step "ROM: $ROM_PATH ($best_name, $ROM_CODE_OUT)"
}

check_tools() {
  local c v major minor
  for c in cmake ninja shasum git "${CC:-clang}" "${CXX:-clang++}"; do
    command -v "$c" >/dev/null || fail "$c is not installed (install Xcode Command Line Tools and 'brew install cmake ninja')"
  done
  v=$(cmake --version | head -1 | grep -Eo '[0-9]+\.[0-9]+' | head -1)
  major=${v%%.*}
  minor=${v#*.}
  if (( major < 3 || (major == 3 && minor < 28) )); then
    fail "CMake 3.28+ is required (found $v)"
  fi
}

prepare_sources() {
  if [[ -n "${MELONDS_DIR:-}" ]]; then
    step "melonDS source: $MELONDS_DIR"
  elif [[ -f "$REPO/third_party/melonDS/src/NDS.cpp" ]]; then
    step "melonDS submodule: present"
  else
    run git -C "$REPO" submodule update --init --depth 1
    [[ -f "$REPO/third_party/melonDS/src/NDS.cpp" ]] || fail "melonDS submodule is still missing"
  fi
}

find_rom
check_tools
prepare_sources

if (( clean )); then run rm -rf -- "$BUILD_DIR"; fi

configure=(--preset macos-release "-DPH_ROM=$ROM_PATH")
[[ -n "${FETCHCONTENT_SOURCE_DIR_SDL3:-}" ]] && configure+=("-DFETCHCONTENT_SOURCE_DIR_SDL3=$FETCHCONTENT_SOURCE_DIR_SDL3")
[[ -n "${MELONDS_DIR:-}" ]] && configure+=("-DMELONDS_DIR=$MELONDS_DIR")
run cmake "${configure[@]}"

run cmake --build --preset macos-release --parallel "${jobs:-$(sysctl -n hw.ncpu)}"

if (( tests )); then run ctest --preset macos-release --output-on-failure; fi

exe="$BUILD_DIR/frontend/PhantomHourglass"
lib="$BUILD_DIR/frontend/libph_game.dylib"
[[ -f "$lib" ]] || lib="$BUILD_DIR/frontend/libph_game.so"

if (( dry_run )); then step "would produce $exe and $lib"; step 'DRY RUN OK'; exit 0; fi
[[ -f "$exe" && -f "$lib" ]] || fail "build finished but $exe / $lib are missing"

mkdir -p "$GAME_DIR/rom" "$GAME_DIR/data/saves"
cp -f -- "$exe" "$GAME_DIR/"
cp -f -- "$lib" "$GAME_DIR/libph_game.dylib"
cp -f -- "$ROM_PATH" "$GAME_DIR/rom/$ROM_CODE_OUT.nds"
: > "$GAME_DIR/portable.txt"
cat > "$GAME_DIR/play.sh" <<EOF
#!/bin/sh
cd "\$(dirname "\$0")" || exit 1
exec ./PhantomHourglass "rom/${ROM_CODE_OUT}.nds" "\$@"
EOF
chmod +x "$GAME_DIR/play.sh"
step "BUILT: $GAME_DIR/play.sh"
