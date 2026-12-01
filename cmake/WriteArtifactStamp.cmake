# Only a successful link can verify a game module; configuration alone cannot.
file(SHA256 "${PH_MODULE}" PH_MODULE_SHA256)
file(WRITE "${PH_MODULE}.ph-build.json.tmp"
  "{\"romSha1\":\"${PH_ROM_SHA1}\",\"romCode\":\"${PH_ROM_CODE}\",\"moduleSha256\":\"${PH_MODULE_SHA256}\"}\n")
file(RENAME "${PH_MODULE}.ph-build.json.tmp" "${PH_MODULE}.ph-build.json")
