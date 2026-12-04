# Public Runtime and private, ROM-derived LocalGame are deliberately separate.
if(NOT ANDROID AND TARGET SpiritTracks)
  install(TARGETS SpiritTracks RUNTIME DESTINATION . COMPONENT Runtime)
  install(FILES "${PROJECT_SOURCE_DIR}/README.md" "${PROJECT_SOURCE_DIR}/LICENSE"
                "${PROJECT_SOURCE_DIR}/NOTICE.md" DESTINATION . COMPONENT Runtime)
  set(ST_ARTIFACT_MODULE "")
  set(ST_ARTIFACT_SHA1 "")
  if(TARGET st_game)
    set(ST_ARTIFACT_MODULE "$<TARGET_FILE:st_game>")
    file(SHA1 "${ST_ROM}" ST_ARTIFACT_SHA1)
    configure_file("${CMAKE_CURRENT_LIST_DIR}/ValidateLocalGame.cmake.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/st-validate-local.configured.cmake" @ONLY)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/st-validate-local-$<CONFIG>.cmake"
         INPUT "${CMAKE_CURRENT_BINARY_DIR}/st-validate-local.configured.cmake")
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/st-validate-local-$<CONFIG>.cmake" COMPONENT LocalGame)
    install(TARGETS st_game LIBRARY DESTINATION . COMPONENT LocalGame
                           RUNTIME DESTINATION . COMPONENT LocalGame)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ST_ROM}")
    add_custom_command(TARGET st_game POST_BUILD
      COMMAND "${CMAKE_COMMAND}" "-DST_MODULE=$<TARGET_FILE:st_game>"
              "-DST_ROM_SHA1=${ST_ARTIFACT_SHA1}" "-DST_ROM_CODE=${ST_ROM_CODE}"
              -P "${CMAKE_CURRENT_LIST_DIR}/WriteArtifactStamp.cmake"
      VERBATIM)
    set_property(TARGET st_game APPEND PROPERTY LINK_DEPENDS "${ST_ROM}"
                 "${CMAKE_CURRENT_LIST_DIR}/WriteArtifactStamp.cmake")
  endif()
  file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/st-artifacts-$<CONFIG>.json" CONTENT
"{\n  \"executable\": \"$<TARGET_FILE:SpiritTracks>\",\n  \"module\": \"${ST_ARTIFACT_MODULE}\",\n  \"romSha1\": \"${ST_ARTIFACT_SHA1}\",\n  \"romCode\": \"${ST_ROM_CODE}\"\n}\n")
endif()
