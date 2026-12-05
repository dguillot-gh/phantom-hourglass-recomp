cmake_minimum_required(VERSION 3.28)
# Phantom Tracks: Spirit Tracks. This folder is the game (scripts/game.json, frontend/, game/, android/, tests/); the build
# itself is the engine's (engine/engine.cmake), shared with the suite's other games.
# The program carries its C/C++ runtime (no Visual C++ redistributable to install), for every target including the fetched ones.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(PhantomTracks VERSION 0.2.0 LANGUAGES C CXX)  # (the version: Spirit Tracks's own)

set(NTR_GAME_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
get_filename_component(NTR_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../engine" ABSOLUTE)
include(${NTR_ENGINE_DIR}/engine.cmake)
