# The game's tests (this folder) and the engine's (engine/tests), built for this game.
add_executable(test_common test_common.cpp)
target_link_libraries(test_common PRIVATE ntr_common)
add_test(NAME common COMMAND test_common)

# Frame interpolation's stream matching and blending (no melonDS or game data needed).
add_executable(test_gx ${NTR_ENGINE_DIR}/tests/test_gx.cpp ${NTR_ENGINE_DIR}/runtime/src/gx_match.cpp)
target_include_directories(test_gx PRIVATE ${NTR_ENGINE_DIR}/runtime/src)
add_test(NAME gx COMMAND test_gx)

# What the DS sees of the host's buttons (taps, mashing) against a game that reads them every second frame.
add_executable(test_input ${NTR_ENGINE_DIR}/tests/test_input.cpp)
target_include_directories(test_input PRIVATE ${NTR_ENGINE_DIR}/runtime/src)
add_test(NAME input COMMAND test_input)

# Local offline achievements evaluator & persistence (RetroAchievements set #14323).
if(TARGET SDL3::Headers)
add_executable(test_achievements test_achievements.cpp ${NTR_GAME_DIR}/frontend/src/achievements.cpp)
target_include_directories(test_achievements PRIVATE ${NTR_GAME_DIR}/frontend/src ${NTR_ENGINE_DIR}/frontend/src ${NTR_ENGINE_DIR}/runtime/include)
target_link_libraries(test_achievements PRIVATE SDL3::Headers)
add_test(NAME achievements COMMAND test_achievements)
endif()

# The pad editor's button map: defaults, presets, rebinding with swaps, the settings file (no SDL needed).
add_executable(test_button_map ${NTR_ENGINE_DIR}/tests/test_button_map.cpp ${NTR_ENGINE_DIR}/frontend/src/button_map.cpp)
target_include_directories(test_button_map PRIVATE ${NTR_GAME_DIR}/frontend/src ${NTR_ENGINE_DIR}/frontend/src ${NTR_ENGINE_DIR}/runtime/include)
add_test(NAME button_map COMMAND test_button_map)

# Button actions: what the game still sees of the buttons, and the pointer on the game's screens (no game needed).
add_executable(test_actions test_actions.cpp ${NTR_GAME_DIR}/frontend/src/ph_actions.cpp)
target_include_directories(test_actions PRIVATE ${NTR_GAME_DIR}/frontend/src ${NTR_ENGINE_DIR}/frontend/src ${NTR_ENGINE_DIR}/runtime/include)
add_test(NAME actions COMMAND test_actions)

# The CPU model in bug reports and the log (frontend/src/cpu_info.cpp): /proc/cpuinfo parsing, name tidying.
add_executable(test_cpu_info ${NTR_ENGINE_DIR}/tests/test_cpu_info.cpp ${NTR_ENGINE_DIR}/frontend/src/cpu_info.cpp)
target_include_directories(test_cpu_info PRIVATE ${NTR_GAME_DIR}/frontend/src ${NTR_ENGINE_DIR}/frontend/src)
if(WIN32)
  target_link_libraries(test_cpu_info PRIVATE advapi32)
endif()
add_test(NAME cpu_info COMMAND test_cpu_info)
