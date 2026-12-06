# Phantom Tracks Universal PC Launcher (PhantomTracks.exe / PhantomTracks)
set(NTR_ENGINE_SRC ${NTR_ENGINE_DIR}/frontend/src)

execute_process(COMMAND git rev-parse --short=7 HEAD WORKING_DIRECTORY ${NTR_REPO_DIR}
                OUTPUT_VARIABLE SUITE_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git status --porcelain --untracked-files=no WORKING_DIRECTORY ${NTR_REPO_DIR}
                OUTPUT_VARIABLE SUITE_GIT_DIRTY OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT SUITE_GIT_COMMIT)
  set(SUITE_GIT_COMMIT "unknown")
elseif(SUITE_GIT_DIRTY)
  string(APPEND SUITE_GIT_COMMIT "-dirty")
endif()
set(SUITE_VERSION "${PROJECT_VERSION}" CACHE STRING "Version shown in Phantom Tracks launcher")
set(SUITE_BUILD_LABEL "v${SUITE_VERSION} (${SUITE_GIT_COMMIT})")

set(NTR_GAME_TITLE "Phantom Tracks")
set(NTR_GAME_SHORT "ntr")
set(NTR_LOG_TAG "phantomtracks")
set(NTR_REPORT_REPO "dguillot-gh/phantom-tracks")
configure_file(${NTR_ENGINE_SRC}/game_info.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/game_info.hpp @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/generated)

# Fetch SDL3 (shared with runtime if offline source dir is provided)
include(FetchContent)
FetchContent_Declare(
  SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG        release-3.4.22
  GIT_SHALLOW    TRUE
)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SDL3)

# Embedded HD font (Inter Bold)
set(SUITE_HD_FONT_SRC ${CMAKE_CURRENT_BINARY_DIR}/hd_font_data.cpp)
add_custom_command(
  OUTPUT ${SUITE_HD_FONT_SRC}
  COMMAND ${CMAKE_COMMAND}
          -D INPUT=${NTR_ENGINE_DIR}/frontend/res/fonts/Inter-Bold.ttf
          -D OUTPUT=${SUITE_HD_FONT_SRC} -D NS=suite
          -P ${NTR_ENGINE_DIR}/cmake/EmbedFont.cmake
  DEPENDS ${NTR_ENGINE_DIR}/frontend/res/fonts/Inter-Bold.ttf ${NTR_ENGINE_DIR}/cmake/EmbedFont.cmake
  COMMENT "Embedding HD font (Inter-Bold.ttf) for Phantom Tracks"
  VERBATIM)

# Embedded TinyCC + runtime headers + both PH and ST recompiler configs
set(TCC_DIR ${NTR_ENGINE_DIR}/third_party/tinycc)
set(SUITE_TOOLCHAIN_CPP ${CMAKE_CURRENT_BINARY_DIR}/embedded_toolchain_data.cpp)
file(GLOB_RECURSE SUITE_TOOLCHAIN_INPUTS CONFIGURE_DEPENDS
     ${TCC_DIR}/include/* ${TCC_DIR}/win32/lib/* ${NTR_ENGINE_DIR}/runtime/include/*
     ${NTR_REPO_DIR}/games/ph/frontend/config/* ${NTR_REPO_DIR}/games/st/frontend/config/*)
add_custom_command(
  OUTPUT ${SUITE_TOOLCHAIN_CPP}
  COMMAND ${CMAKE_COMMAND} -DOUT=${SUITE_TOOLCHAIN_CPP} -DTCC=${TCC_DIR} -DONDEVICE=${NTR_ENGINE_DIR}/tools/ondevice
          -DRT=${NTR_ENGINE_DIR}/runtime/include
          -DCFG_PH=${NTR_REPO_DIR}/games/ph/frontend/config
          -DCFG_ST=${NTR_REPO_DIR}/games/st/frontend/config
          -P ${NTR_ENGINE_DIR}/tools/embed_toolchain.cmake
  DEPENDS ${NTR_ENGINE_DIR}/tools/embed_toolchain.cmake ${SUITE_TOOLCHAIN_INPUTS}
          ${NTR_ENGINE_DIR}/tools/ondevice/stdint.h ${NTR_ENGINE_DIR}/tools/ondevice/string.h
          ${NTR_ENGINE_DIR}/tools/ondevice/dllstart.c
  VERBATIM)

add_executable(PhantomTracks
  ${NTR_ENGINE_DIR}/launcher/pc_suite_main.cpp
  ${NTR_ENGINE_SRC}/pc_launcher.cpp
  ${NTR_ENGINE_SRC}/game_builder.cpp
  ${NTR_ENGINE_SRC}/embedded_toolchain.cpp
  ${SUITE_TOOLCHAIN_CPP}
  ${SUITE_HD_FONT_SRC}
  ${TCC_DIR}/libtcc.c
)
target_compile_definitions(PhantomTracks PRIVATE
  NTR_SUITE_BUILD=1
  "NTR_BUILD_LABEL=\"${SUITE_BUILD_LABEL}\""
  "NTR_HD_FONT_NS=suite"
)
target_include_directories(PhantomTracks PRIVATE
  ${NTR_ENGINE_SRC}
  ${NTR_ENGINE_DIR}/third_party/stb
  ${TCC_DIR}
)
set_source_files_properties(${TCC_DIR}/libtcc.c PROPERTIES COMPILE_OPTIONS "-w" COMPILE_DEFINITIONS "ONE_SOURCE=1")
set_target_properties(PhantomTracks PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

if(WIN32)
  target_sources(PhantomTracks PRIVATE ${NTR_ENGINE_SRC}/win_pick.cpp)
  target_include_directories(PhantomTracks PRIVATE ${TCC_DIR}/config/windows)
  target_link_libraries(PhantomTracks PRIVATE comdlg32 shell32 user32)
  if(MSVC)
    target_link_options(PhantomTracks PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
  else()
    target_link_options(PhantomTracks PRIVATE -mwindows)
  endif()
elseif(UNIX AND NOT APPLE)
  target_include_directories(PhantomTracks PRIVATE ${TCC_DIR}/config/linux)
endif()

set(NTR_PC_CLANG_DIR "" CACHE PATH "Folder with clang + lld to pack into PhantomTracks for optimised builds")
if(NTR_PC_CLANG_DIR)
  enable_language(ASM)
  set(SUITE_CLANG_OUT ${CMAKE_CURRENT_BINARY_DIR}/clang_pack)
  file(MAKE_DIRECTORY ${SUITE_CLANG_OUT})
  file(GLOB SUITE_CLANG_INPUTS CONFIGURE_DEPENDS ${NTR_PC_CLANG_DIR}/*)
  add_custom_command(
    OUTPUT ${SUITE_CLANG_OUT}/clang_pack_index.cpp ${SUITE_CLANG_OUT}/clang_pack.S ${SUITE_CLANG_OUT}/clang_pack.bin
    COMMAND ${CMAKE_COMMAND} -DDIR=${NTR_PC_CLANG_DIR} -DOUT=${SUITE_CLANG_OUT} -P ${NTR_ENGINE_DIR}/tools/embed_clang.cmake
    DEPENDS ${NTR_ENGINE_DIR}/tools/embed_clang.cmake ${SUITE_CLANG_INPUTS}
    VERBATIM)
  set_source_files_properties(${SUITE_CLANG_OUT}/clang_pack.S PROPERTIES OBJECT_DEPENDS ${SUITE_CLANG_OUT}/clang_pack.bin)
  set_source_files_properties(${SUITE_CLANG_OUT}/clang_pack_index.cpp PROPERTIES INCLUDE_DIRECTORIES "${NTR_ENGINE_SRC}")
  target_sources(PhantomTracks PRIVATE ${NTR_ENGINE_SRC}/pc_optimizer.cpp ${SUITE_CLANG_OUT}/clang_pack_index.cpp ${SUITE_CLANG_OUT}/clang_pack.S)
  target_compile_definitions(PhantomTracks PRIVATE NTR_PC_CLANG=1)
endif()

target_link_libraries(PhantomTracks PRIVATE ntr_common ntr_recomp SDL3::SDL3-static)
