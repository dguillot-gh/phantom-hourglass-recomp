# Only a successful link can verify a game module; configuration alone cannot.
file(SHA256 "${ST_MODULE}" ST_MODULE_SHA256)
file(WRITE "${ST_MODULE}.st-build.json.tmp"
  "{\"romSha1\":\"${ST_ROM_SHA1}\",\"romCode\":\"${ST_ROM_CODE}\",\"moduleSha256\":\"${ST_MODULE_SHA256}\"}\n")
file(RENAME "${ST_MODULE}.st-build.json.tmp" "${ST_MODULE}.st-build.json")
