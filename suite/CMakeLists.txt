cmake_minimum_required(VERSION 3.28)
# Phantom Tracks Universal Suite: builds the shared recompiler/common/builder, the universal launcher
# (PhantomTracks on PC, libntrbuild + libph_main + libst_main on Android), and tests.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(PhantomTracksSuite VERSION 0.1.0 LANGUAGES C CXX)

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

get_filename_component(NTR_REPO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(NTR_ENGINE_DIR "${NTR_REPO_DIR}/engine")
set(NTR_SUITE_BUILD ON CACHE BOOL "Build universal suite (registers both PH and ST)" FORCE)

option(FFCC_PACKAGE "Build for a release package" OFF)
if(FFCC_PACKAGE)
  if(MSVC)
    add_compile_options("/clang:-ffile-prefix-map=${NTR_REPO_DIR}=." "/clang:-ffile-prefix-map=${CMAKE_BINARY_DIR}=.build")
    add_link_options(/Brepro "/PDBALTPATH:%_PDB%")
  else()
    add_compile_options("-ffile-prefix-map=${NTR_REPO_DIR}=." "-ffile-prefix-map=${CMAKE_BINARY_DIR}=.build")
    add_link_options(-static-libstdc++ -static-libgcc)
  endif()
endif()

option(FFCC_BUILD_TESTS "Build unit tests" ON)
option(NTR_BUILD_LAUNCHER "Build the universal PC launcher (PhantomTracks)" ON)

add_subdirectory(${NTR_ENGINE_DIR}/common common)
add_subdirectory(${NTR_ENGINE_DIR}/recompiler recompiler)
if(NOT ANDROID)
  add_subdirectory(${NTR_ENGINE_DIR}/tools tools)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/frontend/CMakeLists.txt" AND NTR_BUILD_LAUNCHER AND NOT ANDROID)
  add_subdirectory(frontend frontend)
endif()

if(FFCC_BUILD_TESTS AND NOT ANDROID)
  enable_testing()
  add_subdirectory(tests tests)
endif()
