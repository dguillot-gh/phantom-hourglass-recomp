# Phantom Tracks: the engine's build, included by a game's top-level CMakeLists.txt (games/<game>/CMakeLists.txt)
# after its project(). The game sets NTR_GAME_DIR (its folder) and NTR_ENGINE_DIR (this folder); its names (PH_ROM,
# ph_game, PhantomHourglass) come from its scripts/game.json (cmake/GameMetadata.cmake).
if(NOT DEFINED NTR_GAME_DIR OR NOT DEFINED NTR_ENGINE_DIR)
  message(FATAL_ERROR "Configure a game (games/<game>), not the engine: it sets NTR_GAME_DIR and NTR_ENGINE_DIR")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8 /wd4100 /wd4201)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

include(${NTR_ENGINE_DIR}/cmake/GameMetadata.cmake)
set(ntr_rom_var ${NTR_GAME_PREFIX_UPPER}_ROM)
string(JSON ntr_game_name GET "${NTR_GAME_METADATA}" name)

# Path to the user's own ROM. Only needed for steps that generate code from it (dev mode).
set(${ntr_rom_var} "" CACHE FILEPATH "Path to your own ${ntr_game_name} (USA or Europe) dump: the game is recompiled from it")

# A build for a release package (tools/package.py): no path of the build machine ends up in the binary or its debug info.
# (The repository's root, so both engine/ and games/<game>/ paths become relative.)
get_filename_component(NTR_REPO_DIR "${NTR_ENGINE_DIR}/.." ABSOLUTE)  # (also: the .git the build label reads, LICENSE)
option(FFCC_PACKAGE "Build for a release package" OFF)
if(FFCC_PACKAGE)
  if(MSVC)
    add_compile_options("/clang:-ffile-prefix-map=${NTR_REPO_DIR}=." "/clang:-ffile-prefix-map=${CMAKE_BINARY_DIR}=.build")
    add_link_options(/Brepro "/PDBALTPATH:%_PDB%")
  else()
    add_compile_options("-ffile-prefix-map=${NTR_REPO_DIR}=." "-ffile-prefix-map=${CMAKE_BINARY_DIR}=.build")
    add_link_options(-static-libstdc++ -static-libgcc)  # (the package runs on systems with other versions of them)
  endif()
endif()

option(FFCC_BUILD_TESTS "Build unit tests" ON)
option(FFCC_BUILD_GAME "Build the runtime and game executable (needs the melonDS submodule)" ON)

# The ROM is checked against scripts/game.json (SHA-1, header, region); its config folder comes from there too.
# The results go to the game's own CMake under its prefix (PH_ROM_CODE, PH_ROM_SHA1, PH_CONFIG_CODE).
if(${ntr_rom_var})
  get_filename_component(${ntr_rom_var} "${${ntr_rom_var}}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")
endif()
ntr_validate_rom("${${ntr_rom_var}}" ${NTR_GAME_PREFIX_UPPER}_ROM_CODE ${NTR_GAME_PREFIX_UPPER}_ROM_SHA1)
ntr_rom_config("${${NTR_GAME_PREFIX_UPPER}_ROM_SHA1}" "${${NTR_GAME_PREFIX_UPPER}_ROM_CODE}"
               ${NTR_GAME_PREFIX_UPPER}_CONFIG_CODE)
include(${NTR_ENGINE_DIR}/cmake/BuildMetadata.cmake)

add_subdirectory(${NTR_ENGINE_DIR}/common common)
option(${NTR_GAME_PREFIX_UPPER}_SHELL
       "Android: a shell APK that builds the game on the phone (recompiler + TinyCC inside, no game)" OFF)
if(NOT ANDROID)  # (the phone build takes the game's C from a PC build: no recompiler or tools there)
  add_subdirectory(${NTR_ENGINE_DIR}/recompiler recompiler)
  add_subdirectory(${NTR_ENGINE_DIR}/tools tools)
elseif(${NTR_GAME_PREFIX_UPPER}_SHELL)  # (the shell APK recompiles on the phone)
  add_subdirectory(${NTR_ENGINE_DIR}/recompiler recompiler)
endif()
if(FFCC_BUILD_GAME)
  add_subdirectory(${NTR_ENGINE_DIR}/third_party third_party)
  add_subdirectory(${NTR_ENGINE_DIR}/runtime runtime)
  add_subdirectory(${NTR_GAME_DIR}/frontend frontend)
endif()

if(FFCC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(${NTR_GAME_DIR}/tests tests)
endif()

# The build CLI's own tests (engine/scripts/tests): Python, no ROM; run for this game (NTR_GAME_DIR).
if(FFCC_BUILD_TESTS AND NOT ANDROID)
  find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
  add_test(NAME build_scripts COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 "NTR_GAME_DIR=${NTR_GAME_DIR}"
           ${Python3_EXECUTABLE} -m unittest discover -s ${NTR_ENGINE_DIR}/scripts/tests -v)
  set_tests_properties(build_scripts PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" LABELS "python;tooling")
endif()
