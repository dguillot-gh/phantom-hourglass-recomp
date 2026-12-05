# Phantom Hourglass: the recompiled game (ph_game, from the player's ROM) and the program (PhantomHourglass).
# PH_CONFIG_CODE is selected and validated from scripts/game.json by the root project.
# The engine's frontend files (engine/frontend/src), shared by the games; this folder's src/ is the game's own.
set(NTR_ENGINE_SRC ${NTR_ENGINE_DIR}/frontend/src)
set(PH_CONFIG ${CMAKE_CURRENT_SOURCE_DIR}/config/${PH_CONFIG_CODE})
if(PH_ROM)
  message(STATUS "Phantom Hourglass config: ${PH_CONFIG_CODE} (${PH_CONFIG})")
endif()
# The version and commit the program shows (menu header, window title): "v0.1.0 (abc1234)", "-dirty" with local changes.
execute_process(COMMAND git rev-parse --short=7 HEAD WORKING_DIRECTORY ${NTR_REPO_DIR}
                OUTPUT_VARIABLE PH_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
execute_process(COMMAND git status --porcelain --untracked-files=no WORKING_DIRECTORY ${NTR_REPO_DIR}
                OUTPUT_VARIABLE PH_GIT_DIRTY OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT PH_GIT_COMMIT)
  set(PH_GIT_COMMIT "unknown")
elseif(PH_GIT_DIRTY)
  string(APPEND PH_GIT_COMMIT "-dirty")
endif()
# CI passes -DPH_VERSION from the release tag (v0.2.1 -> 0.2.1), so the exe says what the Release says; local builds
# show the project's version.
set(PH_VERSION "${PROJECT_VERSION}" CACHE STRING "Version the program shows (CI: the release tag)")
set(PH_BUILD_LABEL "v${PH_VERSION} (${PH_GIT_COMMIT})")

# The game's identity for the engine's frontend files (engine/frontend/src/game_info.hpp.in -> generated/game_info.hpp),
# scripts/game.json: title, log tag, repository, and the app package (JNI names, module file names).
string(JSON NTR_GAME_TITLE GET "${PH_GAME_METADATA}" name)
string(JSON NTR_LOG_TAG GET "${PH_GAME_METADATA}" logTag)
string(JSON NTR_REPORT_REPO GET "${PH_GAME_METADATA}" github)
string(JSON ntr_package GET "${PH_GAME_METADATA}" package)
string(REGEX REPLACE "^.*[.]" "" NTR_GAME_SHORT "${ntr_package}")      # com.phrecomp.ph -> ph
string(REPLACE "." "_" ntr_jni "${ntr_package}")
set(NTR_JNI_PREFIX "Java_${ntr_jni}_")
string(SUBSTRING "${NTR_GAME_SHORT}" 0 1 ntr_first)
string(SUBSTRING "${NTR_GAME_SHORT}" 1 -1 ntr_rest)
string(TOUPPER "${ntr_first}" ntr_first)
set(NTR_INPUT_CLASS "${ntr_first}${ntr_rest}Input")                      # PhInput (DualDisplay.java, the bridge)
configure_file(${NTR_ENGINE_SRC}/game_info.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/game_info.hpp @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/generated)
if(EXISTS ${NTR_REPO_DIR}/.git)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${NTR_REPO_DIR}/.git)
endif()

# Embedded HD font (Inter Bold, SIL OFL 1.1) for optional vector text rendering.
set(PH_HD_FONT_SRC ${CMAKE_CURRENT_BINARY_DIR}/hd_font_data.cpp)
add_custom_command(
  OUTPUT ${PH_HD_FONT_SRC}
  COMMAND ${CMAKE_COMMAND}
          -D INPUT=${NTR_ENGINE_DIR}/frontend/res/fonts/Inter-Bold.ttf
          -D OUTPUT=${PH_HD_FONT_SRC} -D NS=ph
          -P ${NTR_ENGINE_DIR}/cmake/EmbedFont.cmake
  DEPENDS ${NTR_ENGINE_DIR}/frontend/res/fonts/Inter-Bold.ttf ${NTR_ENGINE_DIR}/cmake/EmbedFont.cmake
  COMMENT "Embedding HD font (Inter-Bold.ttf)"
  VERBATIM)

# ---- Android: the game's C comes from a PC build (recomp_generated), compiled here for the phone ----
if(ANDROID)
  set(PH_GENERATED_DIR "" CACHE PATH "The recomp_generated folder of a PC build (scripts/build.py build --generate-only)")
  if(PH_SHELL)
    # The shell APK: no game inside. libphbuild = the recompiler + TinyCC (LGPL, kept in its own library), which build
    # files/game/libph_game.so on the phone from the player's ROM (android_build.cpp).
    set(TCC_DIR ${NTR_ENGINE_DIR}/third_party/tinycc)
    add_library(phbuild SHARED ${NTR_ENGINE_SRC}/android_build.cpp ${NTR_ENGINE_SRC}/game_builder.cpp src/ph_game.cpp ${TCC_DIR}/libtcc.c)
    set_source_files_properties(${TCC_DIR}/libtcc.c PROPERTIES COMPILE_OPTIONS "-w" COMPILE_DEFINITIONS "ONE_SOURCE=1")
    target_include_directories(phbuild PRIVATE src ${NTR_ENGINE_SRC} ${TCC_DIR}/config/android ${TCC_DIR})
    target_compile_options(phbuild PRIVATE -O2)
    target_link_libraries(phbuild PRIVATE ntr_recomp ntr_common log)
  elseif(NOT EXISTS "${PH_GENERATED_DIR}/func_table.c")
    message(FATAL_ERROR "PH_GENERATED_DIR must be a PC build's recomp_generated folder (run scripts/build.py build --generate-only first)")
  endif()
  if(NOT PH_SHELL)
    file(GLOB PH_GEN_SHARDS CONFIGURE_DEPENDS "${PH_GENERATED_DIR}/funcs_*.c")
    add_library(ph_game SHARED ${PH_GENERATED_DIR}/func_table.c ${PH_GEN_SHARDS})
    target_include_directories(ph_game PRIVATE ${PH_GENERATED_DIR} ${NTR_ENGINE_DIR}/runtime/include)
    target_compile_definitions(ph_game PRIVATE NTR_GAME_MODULE=1)
    set_target_properties(ph_game PROPERTIES C_VISIBILITY_PRESET hidden)
    target_compile_options(ph_game PRIVATE -w -ffreestanding -fno-stack-protector -O2)
    target_link_options(ph_game PRIVATE -nostdlib)
  endif()

  # SDL's Android activity loads the program as libmain.so and calls its SDL_main.
  add_library(main SHARED src/main.cpp ${NTR_ENGINE_SRC}/game_module.cpp src/ph_game.cpp src/ph_hooks.cpp src/ph_stick.cpp src/ph_temple.cpp src/ph_warp.cpp src/ph_text.cpp
              ${PH_HD_FONT_SRC} ${NTR_ENGINE_SRC}/png.cpp ${NTR_ENGINE_SRC}/android_bridge.cpp ${NTR_ENGINE_SRC}/pad_input.cpp ${NTR_ENGINE_SRC}/second_display.cpp ${NTR_ENGINE_SRC}/gl_present.cpp ${NTR_ENGINE_SRC}/gles_compat.cpp
              src/achievements.cpp ${NTR_ENGINE_SRC}/log_file.cpp ${NTR_ENGINE_SRC}/perf_log.cpp ${NTR_ENGINE_SRC}/cpu_info.cpp ${NTR_ENGINE_SRC}/button_map.cpp src/ph_actions.cpp src/ph_pad_hooks.cpp)
  target_include_directories(main PRIVATE src ${NTR_ENGINE_SRC} ${NTR_ENGINE_DIR}/third_party/stb)
  target_compile_options(main PRIVATE -O2)
  target_link_libraries(main PRIVATE ntr_runtime ntr_common SDL3::SDL3-static android log EGL
                        "$<LINK_GROUP:RESCAN,ntr_runtime,melonds_core>")
  if(NOT PH_SHELL)
    add_dependencies(main ph_game)
  endif()
  return()
endif()

# ---- the recompiled game: built only with PH_ROM (it is generated from the player's own ROM, never committed) ----
if(PH_ROM)
  set(PH_GEN_DIR ${CMAKE_BINARY_DIR}/recomp_generated)
  # ntr-recomp writes func_table.c and 64 shards funcs_000.c .. funcs_063.c (plus funcs.h).
  set(PH_GEN_SOURCES ${PH_GEN_DIR}/func_table.c)
  foreach(i RANGE 63)
    if(i LESS 10)
      set(n "00${i}")
    else()
      set(n "0${i}")
    endif()
    list(APPEND PH_GEN_SOURCES ${PH_GEN_DIR}/funcs_${n}.c)
  endforeach()

  add_custom_command(
    OUTPUT ${PH_GEN_SOURCES} ${PH_GEN_DIR}/funcs.h
    COMMAND ntr-recomp --rom "${PH_ROM}" --config "${PH_CONFIG}" --out "${PH_GEN_DIR}"
            --report "${CMAKE_BINARY_DIR}/recomp_report.txt"
    DEPENDS ntr-recomp ${PH_CONFIG}/functions.txt ${PH_CONFIG}/hooks.txt ${PH_CONFIG}/regions.txt "${PH_ROM}"
    COMMENT "Recompiling the game's code from your ROM"
    VERBATIM)
  # Only the C (what the Android build needs): cmake --build --preset release --target ph_generate
  add_custom_target(ph_generate DEPENDS ${PH_GEN_SOURCES} ${PH_GEN_DIR}/funcs.h)

  # A freestanding shared library: the runtime's services reach it through a table when it is loaded (ntr/recomp.h).
  add_library(ph_game MODULE ${PH_GEN_SOURCES})
  if(APPLE)
    set_target_properties(ph_game PROPERTIES SUFFIX ".dylib")
  endif()
  target_include_directories(ph_game PRIVATE ${PH_GEN_DIR} ${NTR_ENGINE_DIR}/runtime/include)
  target_compile_definitions(ph_game PRIVATE NTR_GAME_MODULE=1)
  set_target_properties(ph_game PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    C_VISIBILITY_PRESET hidden)
  set(PH_GAME_OPT "" CACHE STRING "Optimization flag for the recompiled game (default /O1 or -O1)")
  if(MSVC)
    if(NOT PH_GAME_OPT)
      set(PH_GAME_OPT /O1)
    endif()
    target_compile_options(ph_game PRIVATE /w /GS- /Zl ${PH_GAME_OPT})
    target_link_options(ph_game PRIVATE /NODEFAULTLIB /NOENTRY)
  else()
    if(NOT PH_GAME_OPT)
      set(PH_GAME_OPT -O1)
    endif()
    target_compile_options(ph_game PRIVATE -w -ffreestanding -fno-stack-protector ${PH_GAME_OPT})
    if(NOT APPLE)
      target_link_options(ph_game PRIVATE -nostdlib)
    endif()
  endif()
else()
  message(STATUS "PH_ROM not set: building the program only (it needs ph_game next to it to play)")
endif()

# ---- the program ----
add_executable(PhantomHourglass src/main.cpp ${NTR_ENGINE_SRC}/pad_input.cpp ${NTR_ENGINE_SRC}/game_module.cpp src/ph_game.cpp src/ph_hooks.cpp src/ph_stick.cpp src/ph_temple.cpp src/ph_warp.cpp src/ph_text.cpp
               ${PH_HD_FONT_SRC} ${NTR_ENGINE_SRC}/png.cpp ${NTR_ENGINE_SRC}/gl_present.cpp src/menu.cpp src/achievements.cpp
               ${NTR_ENGINE_SRC}/log_file.cpp ${NTR_ENGINE_SRC}/perf_log.cpp ${NTR_ENGINE_SRC}/bug_report.cpp ${NTR_ENGINE_SRC}/cpu_info.cpp ${NTR_ENGINE_SRC}/button_map.cpp src/ph_actions.cpp src/ph_pad_hooks.cpp)
target_compile_definitions(PhantomHourglass PRIVATE "PH_BUILD_LABEL=\"${PH_BUILD_LABEL}\"" "NTR_BUILD_LABEL=\"${PH_BUILD_LABEL}\"")
target_include_directories(PhantomHourglass PRIVATE src ${NTR_ENGINE_SRC} ${NTR_ENGINE_DIR}/third_party/stb)
set_target_properties(PhantomHourglass PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
if(PH_ROM)
  add_dependencies(PhantomHourglass ph_game)  # (built together, next to the program)
endif()
target_link_libraries(PhantomHourglass PRIVATE ntr_runtime ntr_common SDL3::SDL3-static)

# ---- first-run setup: the program builds ph_game from the player's ROM itself (game_builder.cpp: the recompiler +
# TinyCC, LGPL), into the data folder. Its headers and the recompiler configs (both releases) are packed into the
# program. ----
if(WIN32 OR (UNIX AND NOT APPLE))  # (Windows and desktop Linux; Android returned above)
  set(TCC_DIR ${NTR_ENGINE_DIR}/third_party/tinycc)
  target_sources(PhantomHourglass PRIVATE ${NTR_ENGINE_SRC}/game_builder.cpp ${NTR_ENGINE_SRC}/pc_launcher.cpp ${TCC_DIR}/libtcc.c)
  if(WIN32)
    target_sources(PhantomHourglass PRIVATE ${NTR_ENGINE_SRC}/win_pick.cpp)
    target_link_libraries(PhantomHourglass PRIVATE comdlg32)
    target_include_directories(PhantomHourglass PRIVATE ${TCC_DIR}/config/windows)
  else()
    target_include_directories(PhantomHourglass PRIVATE ${TCC_DIR}/config/linux)
  endif()
  set_source_files_properties(${TCC_DIR}/libtcc.c PROPERTIES COMPILE_OPTIONS "-w" COMPILE_DEFINITIONS "ONE_SOURCE=1")
  set_source_files_properties(${NTR_ENGINE_SRC}/game_builder.cpp PROPERTIES INCLUDE_DIRECTORIES "${TCC_DIR}")
  target_link_libraries(PhantomHourglass PRIVATE ntr_recomp)
  target_compile_definitions(PhantomHourglass PRIVATE PH_PC_SETUP=1)
  # The compiler's support files are packed into the exe (unpacked to the data folder only while building).
  set(PH_TOOLCHAIN_CPP ${CMAKE_CURRENT_BINARY_DIR}/embedded_toolchain_data.cpp)
  set(PH_CONFIG_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/config)
  file(GLOB_RECURSE PH_TOOLCHAIN_INPUTS CONFIGURE_DEPENDS ${TCC_DIR}/include/* ${TCC_DIR}/win32/lib/*
       ${NTR_ENGINE_DIR}/runtime/include/* ${PH_CONFIG_ROOT}/*)
  add_custom_command(OUTPUT ${PH_TOOLCHAIN_CPP}
    COMMAND ${CMAKE_COMMAND} -DOUT=${PH_TOOLCHAIN_CPP} -DTCC=${TCC_DIR} -DONDEVICE=${NTR_ENGINE_DIR}/tools/ondevice
            -DRT=${NTR_ENGINE_DIR}/runtime/include -DCFG=${PH_CONFIG_ROOT}
            -P ${NTR_ENGINE_DIR}/tools/embed_toolchain.cmake
    DEPENDS ${NTR_ENGINE_DIR}/tools/embed_toolchain.cmake ${PH_TOOLCHAIN_INPUTS}
            ${NTR_ENGINE_DIR}/tools/ondevice/stdint.h ${NTR_ENGINE_DIR}/tools/ondevice/string.h
            ${NTR_ENGINE_DIR}/tools/ondevice/dllstart.c
    VERBATIM)
  target_sources(PhantomHourglass PRIVATE ${NTR_ENGINE_SRC}/embedded_toolchain.cpp ${PH_TOOLCHAIN_CPP})
  set_source_files_properties(${PH_TOOLCHAIN_CPP} PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src;${NTR_ENGINE_SRC}")
  # The optimised build (pc_optimizer.cpp): clang + lld packed into the exe too. PH_PC_CLANG_DIR: a folder with
  # clang.exe, ld.lld.exe, their DLLs, libmsvcrt.a, dllstart.c and chkstk_ms.S (CI: build.yml).
  set(PH_DATA_NAME "" CACHE STRING "PC data folder name under %APPDATA%\\PH-Recomp (empty: PhantomHourglass; test builds: their own)")
  if(PH_DATA_NAME)
    target_compile_definitions(PhantomHourglass PRIVATE "PH_DATA_NAME=\"${PH_DATA_NAME}\"")
  endif()
  set(PH_PC_CLANG_DIR "" CACHE PATH "Folder with the clang + lld to pack into the exe for the optimised game build")
  if(PH_PC_CLANG_DIR)
    enable_language(ASM)
    set(PH_CLANG_OUT ${CMAKE_CURRENT_BINARY_DIR}/clang_pack)
    file(MAKE_DIRECTORY ${PH_CLANG_OUT})
    file(GLOB PH_CLANG_INPUTS CONFIGURE_DEPENDS ${PH_PC_CLANG_DIR}/*)
    add_custom_command(OUTPUT ${PH_CLANG_OUT}/clang_pack_index.cpp ${PH_CLANG_OUT}/clang_pack.S ${PH_CLANG_OUT}/clang_pack.bin
      COMMAND ${CMAKE_COMMAND} -DDIR=${PH_PC_CLANG_DIR} -DOUT=${PH_CLANG_OUT} -P ${NTR_ENGINE_DIR}/tools/embed_clang.cmake
      DEPENDS ${NTR_ENGINE_DIR}/tools/embed_clang.cmake ${PH_CLANG_INPUTS}
      VERBATIM)
    set_source_files_properties(${PH_CLANG_OUT}/clang_pack.S PROPERTIES OBJECT_DEPENDS ${PH_CLANG_OUT}/clang_pack.bin)
    set_source_files_properties(${PH_CLANG_OUT}/clang_pack_index.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src;${NTR_ENGINE_SRC}")
    target_sources(PhantomHourglass PRIVATE ${NTR_ENGINE_SRC}/pc_optimizer.cpp ${PH_CLANG_OUT}/clang_pack_index.cpp ${PH_CLANG_OUT}/clang_pack.S)
    target_compile_definitions(PhantomHourglass PRIVATE PH_PC_CLANG=1)
  endif()
endif()
if(NTR_GLES_SHADERS)  # (the gles-test preset: the phone's renderer, its ES shaders and gles_compat, on the PC)
  target_sources(PhantomHourglass PRIVATE ${NTR_ENGINE_SRC}/gles_compat.cpp)
  target_compile_definitions(PhantomHourglass PRIVATE NTR_GLES_TEST=1)
endif()
if(APPLE)
  # Apple's ld64 resolves circular dependencies between static libraries automatically.
  target_link_libraries(PhantomHourglass PRIVATE ntr_runtime melonds_core)
elseif(NOT MSVC)
  # melonDS calls the Platform:: functions ntr_runtime defines and ntr_runtime calls melonDS: rescan them (GNU ld).
  target_link_libraries(PhantomHourglass PRIVATE "$<LINK_GROUP:RESCAN,ntr_runtime,melonds_core>")
endif()
if(WIN32)
  enable_language(RC)
  target_sources(PhantomHourglass PRIVATE ${NTR_ENGINE_DIR}/frontend/app.rc)
  set_source_files_properties(${NTR_ENGINE_DIR}/frontend/app.rc PROPERTIES
    OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/app.ico INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(PhantomHourglass PRIVATE opengl32 user32 advapi32 shell32 ws2_32 iphlpapi)
  # A windowed program (no console window behind it); its output still goes to a redirected stdout/stderr.
  if(MSVC)
    target_link_options(PhantomHourglass PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
  else()
    target_link_options(PhantomHourglass PRIVATE -mwindows)
  endif()
endif()

include(${NTR_ENGINE_DIR}/cmake/InstallGame.cmake)
