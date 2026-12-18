#!/usr/bin/env bash
set -euo pipefail

DEST="${1:-third_party}"
mkdir -p "$DEST"

fetch_and_check() {
  local name="$1"
  local url="$2"
  local expected_sha="$3"
  echo "Downloading $name ..."
  curl -fsSL "$url" -o "$DEST/$name"
  local actual_sha
  actual_sha="$(sha256sum "$DEST/$name" | awk '{print $1}')"
  if [ "$actual_sha" != "$expected_sha" ]; then
    echo "WARNING: SHA-256 mismatch for $name"
    echo "  expected: $expected_sha"
    echo "  actual:   $actual_sha"
    echo "  (upstream master may have updated; review before committing)"
  else
    echo "  OK ($actual_sha)"
  fi
}

fetch_and_check "dr_wav.h"    "https://raw.githubusercontent.com/mackron/dr_libs/master/dr_wav.h"     "b5e762adf507b1d7ed02bc479475b5520a80522f32fa8e25701c4279e50f5969"
fetch_and_check "dr_flac.h"   "https://raw.githubusercontent.com/mackron/dr_libs/master/dr_flac.h"    "bd569c910a7c465e481fd50af84e2871e81e2154e30ac510d98f953cc0d5a546"
fetch_and_check "dr_mp3.h"    "https://raw.githubusercontent.com/mackron/dr_libs/master/dr_mp3.h"     "bd539c0cafee96a73b6075607aa3caae375ca1eda7eeb8479b87b33b16212570"
fetch_and_check "stb_vorbis.c" "https://raw.githubusercontent.com/nothings/stb/master/stb_vorbis.c"     "97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764"
fetch_and_check "miniaudio.h" "https://raw.githubusercontent.com/mackron/miniaudio/master/miniaudio.h"  "6b376c7fbb1352ba1e0e432ab66069b335ea9405e45cb6c30b97ef0f3c9c3e0e"

echo "Done. All 5 third-party headers are in $DEST/."
