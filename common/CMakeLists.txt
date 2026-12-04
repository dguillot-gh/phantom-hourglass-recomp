# The game's own sources the engine libraries need (today: the ROM table, known_roms.cpp).
set(NTR_GAME_DIR "${PROJECT_SOURCE_DIR}/game" CACHE PATH "The game's directory (known_roms.cpp)")

add_library(ntr_common STATIC
  src/blz.cpp
  src/rom.cpp
  src/sha1.cpp
  src/known_roms.cpp
  ${NTR_GAME_DIR}/known_roms.cpp
)
target_include_directories(ntr_common PUBLIC include)
