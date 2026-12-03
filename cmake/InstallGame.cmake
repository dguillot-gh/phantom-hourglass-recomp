# Public Runtime and private, ROM-derived LocalGame are deliberately separate.
if(NOT ANDROID AND TARGET PhantomHourglass)
  install(TARGETS PhantomHourglass RUNTIME DESTINATION . COMPONENT Runtime)
  install(FILES "${PROJECT_SOURCE_DIR}/README.md" "${PROJECT_SOURCE_DIR}/LICENSE"
                "${PROJECT_SOURCE_DIR}/NOTICE.md" DESTINATION . COMPONENT Runtime)
  set(PH_ARTIFACT_MODULE "")
  set(PH_ARTIFACT_SHA1 "")
  if(TARGET ph_game)
    set(PH_ARTIFACT_MODULE "$<TARGET_FILE:ph_game>")
    file(SHA1 "${PH_ROM}" PH_ARTIFACT_SHA1)
    configure_file("${CMAKE_CURRENT_LIST_DIR}/ValidateLocalGame.cmake.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/ph-validate-local.configured.cmake" @ONLY)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ph-validate-local-$<CONFIG>.cmake"
         INPUT "${CMAKE_CURRENT_BINARY_DIR}/ph-validate-local.configured.cmake")
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/ph-validate-local-$<CONFIG>.cmake" COMPONENT LocalGame)
    install(TARGETS ph_game LIBRARY DESTINATION . COMPONENT LocalGame
                           RUNTIME DESTINATION . COMPONENT LocalGame)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PH_ROM}")
    add_custom_command(TARGET ph_game POST_BUILD
      COMMAND "${CMAKE_COMMAND}" "-DPH_MODULE=$<TARGET_FILE:ph_game>"
              "-DPH_ROM_SHA1=${PH_ARTIFACT_SHA1}" "-DPH_ROM_CODE=${PH_CONFIG_CODE}"
              -P "${CMAKE_CURRENT_LIST_DIR}/WriteArtifactStamp.cmake"
      VERBATIM)
    set_property(TARGET ph_game APPEND PROPERTY LINK_DEPENDS "${PH_ROM}"
                 "${CMAKE_CURRENT_LIST_DIR}/WriteArtifactStamp.cmake")
  endif()
  file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/ph-artifacts-$<CONFIG>.json" CONTENT
"{\n  \"executable\": \"$<TARGET_FILE:PhantomHourglass>\",\n  \"module\": \"${PH_ARTIFACT_MODULE}\",\n  \"romSha1\": \"${PH_ARTIFACT_SHA1}\",\n  \"romCode\": \"${PH_CONFIG_CODE}\"\n}\n")
endif()
