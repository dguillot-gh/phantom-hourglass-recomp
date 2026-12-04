# CMake resolves preset inheritance, includes, macros and user-defined binaryDir.
# The CLI reads this result instead of implementing a second preset interpreter.
set(PH_CLI_PRESET "" CACHE STRING "Preset identity for CLI build-directory discovery")
if(PH_CLI_PRESET)
  string(SHA256 preset_key "${PH_CLI_PRESET}")
  set(preset_json "${PH_CLI_PRESET}")
  set(binary_json "${CMAKE_BINARY_DIR}")
  foreach(value preset_json binary_json)
    string(REPLACE "\\" "\\\\" ${value} "${${value}}")
    string(REPLACE "\"" "\\\"" ${value} "${${value}}")
    string(REPLACE "\n" "\\n" ${value} "${${value}}")
    string(REPLACE "\r" "\\r" ${value} "${${value}}")
    string(REPLACE "\t" "\\t" ${value} "${${value}}")
  endforeach()
  file(GENERATE OUTPUT "${PROJECT_SOURCE_DIR}/build/.ph-presets/${preset_key}.json"
    CONTENT "{\"preset\":\"${preset_json}\",\"binaryDir\":\"${binary_json}\"}\n")
endif()
