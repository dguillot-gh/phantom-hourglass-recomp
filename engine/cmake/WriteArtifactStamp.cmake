# Only a successful link can verify a game module; configuration alone cannot.
#   cmake -DNTR_MODULE=<module> -DNTR_STAMP=<.ph-build.json> -DNTR_ROM_SHA1=... -DNTR_ROM_CODE=... -P WriteArtifactStamp.cmake
file(SHA256 "${NTR_MODULE}" NTR_MODULE_SHA256)
file(WRITE "${NTR_MODULE}${NTR_STAMP}.tmp"
  "{\"romSha1\":\"${NTR_ROM_SHA1}\",\"romCode\":\"${NTR_ROM_CODE}\",\"moduleSha256\":\"${NTR_MODULE_SHA256}\"}\n")
file(RENAME "${NTR_MODULE}${NTR_STAMP}.tmp" "${NTR_MODULE}${NTR_STAMP}")
