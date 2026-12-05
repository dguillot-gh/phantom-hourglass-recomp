# CMake resolves preset inheritance, includes, macros and user-defined binaryDir.
# The CLI reads this result instead of implementing a second preset interpreter.
include("${CMAKE_CURRENT_LIST_DIR}/GameMetadata.cmake")
set(${NTR_GAME_PREFIX_UPPER}_CLI_PRESET "" CACHE STRING "Preset identity for CLI build-directory discovery")
set(ntr_cli_preset "${${NTR_GAME_PREFIX_UPPER}_CLI_PRESET}")
if(ntr_cli_preset)
  string(SHA256 preset_key "${ntr_cli_preset}")
  set(preset_json "${ntr_cli_preset}")
  set(binary_json "${CMAKE_BINARY_DIR}")
  foreach(value preset_json binary_json)
    string(REPLACE "\\" "\\\\" ${value} "${${value}}")
    string(REPLACE "\"" "\\\"" ${value} "${${value}}")
    string(REPLACE "\n" "\\n" ${value} "${${value}}")
    string(REPLACE "\r" "\\r" ${value} "${${value}}")
    string(REPLACE "\t" "\\t" ${value} "${${value}}")
  endforeach()
  file(GENERATE OUTPUT "${PROJECT_SOURCE_DIR}/build/.${NTR_GAME_PREFIX}-presets/${preset_key}.json"
    CONTENT "{\"preset\":\"${preset_json}\",\"binaryDir\":\"${binary_json}\"}\n")
endif()
