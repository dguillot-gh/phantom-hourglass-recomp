# The game's own sources the engine libraries need (today: the ROM table, games/<game>/game/known_roms.cpp).

set(NTR_COMMON_SOURCES
  src/blz.cpp
  src/rom.cpp
  src/sha1.cpp
  src/known_roms.cpp
  src/game_registry.cpp
)

if(NTR_SUITE_BUILD)
  get_filename_component(NTR_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
  list(APPEND NTR_COMMON_SOURCES
    ${NTR_REPO_ROOT}/games/ph/game/known_roms.cpp
    ${NTR_REPO_ROOT}/games/st/game/known_roms.cpp
  )
else()
  list(APPEND NTR_COMMON_SOURCES ${NTR_GAME_DIR}/game/known_roms.cpp)
endif()

add_library(ntr_common STATIC ${NTR_COMMON_SOURCES})
target_include_directories(ntr_common PUBLIC include)
if(NTR_SUITE_BUILD)
  target_compile_definitions(ntr_common PUBLIC NTR_SUITE_BUILD=1)
endif()
