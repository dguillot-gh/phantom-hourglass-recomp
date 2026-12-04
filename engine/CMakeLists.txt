cmake_minimum_required(VERSION 3.28)
# The program carries its C/C++ runtime (no Visual C++ redistributable to install), for every target including the fetched ones.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(PHRecomp VERSION 0.1.0 LANGUAGES C CXX)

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

# Path to the user's own ROM. Only needed for steps that generate code from it (dev mode).
set(PH_ROM "" CACHE FILEPATH "Path to your own Phantom Hourglass (USA or Europe) dump: the game is recompiled from it")

# A build for a release package (tools/package.py): no path of the build machine ends up in the binary or its debug info.
option(FFCC_PACKAGE "Build for a release package" OFF)
if(FFCC_PACKAGE)
  if(MSVC)
    add_compile_options("/clang:-ffile-prefix-map=${CMAKE_SOURCE_DIR}=." "/clang:-ffile-prefix-map=${CMAKE_BINARY_DIR}=.build")
    add_link_options(/Brepro "/PDBALTPATH:%_PDB%")
  else()
    add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=." "-ffile-prefix-map=${CMAKE_BINARY_DIR}=.build")
    add_link_options(-static-libstdc++ -static-libgcc)  # (the package runs on systems with other versions of them)
  endif()
endif()

option(FFCC_BUILD_TESTS "Build unit tests" ON)
option(FFCC_BUILD_GAME "Build the runtime and game executable (needs the melonDS submodule)" ON)

include(cmake/GameMetadata.cmake)
if(PH_ROM)
  get_filename_component(PH_ROM "${PH_ROM}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")
endif()
ph_validate_rom("${PH_ROM}" PH_ROM_CODE PH_ROM_SHA1)
ph_rom_config("${PH_ROM_SHA1}" "${PH_ROM_CODE}" PH_CONFIG_CODE)
include(cmake/BuildMetadata.cmake)

add_subdirectory(common)
option(PH_SHELL "Android: a shell APK that builds the game on the phone (recompiler + TinyCC inside, no game)" OFF)
if(NOT ANDROID)  # (the phone build takes the game's C from a PC build: no recompiler or tools there)
  add_subdirectory(recompiler)
  add_subdirectory(tools)
elseif(PH_SHELL)  # (the shell APK recompiles on the phone)
  add_subdirectory(recompiler)
endif()
if(FFCC_BUILD_GAME)
  add_subdirectory(third_party)
  add_subdirectory(runtime)
  add_subdirectory(frontend)
endif()

if(FFCC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# Installation belongs to the frontend directory (its local ROM config is in scope there).
if(FFCC_BUILD_TESTS AND NOT ANDROID)
  find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
  add_test(NAME build_scripts COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1
           ${Python3_EXECUTABLE} -m unittest discover -s ${PROJECT_SOURCE_DIR}/scripts/tests -v)
  set_tests_properties(build_scripts PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}" LABELS "python;tooling")
endif()
