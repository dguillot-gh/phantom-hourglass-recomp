# Public Runtime and private, ROM-derived LocalGame are deliberately separate.
# The game's names come from its game.json (GameMetadata.cmake): the program <stem>, the module <prefix>_game, the
# ROM <PREFIX>_ROM and its code <PREFIX>_ROM_CODE.
include("${CMAKE_CURRENT_LIST_DIR}/GameMetadata.cmake")
set(ntr_exe "${NTR_GAME_STEM}")
set(ntr_module "${NTR_GAME_PREFIX}_game")
set(NTR_ROM "${${NTR_GAME_PREFIX_UPPER}_ROM}")
set(NTR_ROM_CODE "${${NTR_GAME_PREFIX_UPPER}_ROM_CODE}")
set(NTR_STAMP ".${NTR_GAME_PREFIX}-build.json")
if(NOT ANDROID AND TARGET ${ntr_exe})
  install(TARGETS ${ntr_exe} RUNTIME DESTINATION . COMPONENT Runtime)
  set(ntr_license "${PROJECT_SOURCE_DIR}/LICENSE")
  if(DEFINED NTR_REPO_DIR)  # (Phantom Tracks: one LICENSE at the repository's root; README and NOTICE are the game's)
    set(ntr_license "${NTR_REPO_DIR}/LICENSE")
  endif()
  install(FILES "${PROJECT_SOURCE_DIR}/README.md" "${ntr_license}"
                "${PROJECT_SOURCE_DIR}/NOTICE.md" DESTINATION . COMPONENT Runtime)
  set(NTR_ARTIFACT_MODULE "")
  set(NTR_ARTIFACT_SHA1 "")
  if(TARGET ${ntr_module})
    set(NTR_ARTIFACT_MODULE "$<TARGET_FILE:${ntr_module}>")
    file(SHA1 "${NTR_ROM}" NTR_ARTIFACT_SHA1)
    configure_file("${CMAKE_CURRENT_LIST_DIR}/ValidateLocalGame.cmake.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/${NTR_GAME_PREFIX}-validate-local.configured.cmake" @ONLY)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${NTR_GAME_PREFIX}-validate-local-$<CONFIG>.cmake"
         INPUT "${CMAKE_CURRENT_BINARY_DIR}/${NTR_GAME_PREFIX}-validate-local.configured.cmake")
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/${NTR_GAME_PREFIX}-validate-local-$<CONFIG>.cmake" COMPONENT LocalGame)
    install(TARGETS ${ntr_module} LIBRARY DESTINATION . COMPONENT LocalGame
                                  RUNTIME DESTINATION . COMPONENT LocalGame)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${NTR_ROM}")
    add_custom_command(TARGET ${ntr_module} POST_BUILD
      COMMAND "${CMAKE_COMMAND}" "-DNTR_MODULE=$<TARGET_FILE:${ntr_module}>" "-DNTR_STAMP=${NTR_STAMP}"
              "-DNTR_ROM_SHA1=${NTR_ARTIFACT_SHA1}" "-DNTR_ROM_CODE=${NTR_ROM_CODE}"
              -P "${CMAKE_CURRENT_LIST_DIR}/WriteArtifactStamp.cmake"
      VERBATIM)
    set_property(TARGET ${ntr_module} APPEND PROPERTY LINK_DEPENDS "${NTR_ROM}"
                 "${CMAKE_CURRENT_LIST_DIR}/WriteArtifactStamp.cmake")
  endif()
  file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/${NTR_GAME_PREFIX}-artifacts-$<CONFIG>.json" CONTENT
"{\n  \"executable\": \"$<TARGET_FILE:${ntr_exe}>\",\n  \"module\": \"${NTR_ARTIFACT_MODULE}\",\n  \"romSha1\": \"${NTR_ARTIFACT_SHA1}\",\n  \"romCode\": \"${NTR_ROM_CODE}\"\n}\n")
endif()
