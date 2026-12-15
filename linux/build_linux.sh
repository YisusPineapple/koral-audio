#!/usr/bin/env bash
set -euo pipefail

BUILD_DIR="${1:-build-linux}"
cmake -S "$(dirname "$0")/.." -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DKORAL_BUILD_LINUX=ON \
  -DKORAL_BUILD_TESTS=ON

cmake --build "$BUILD_DIR" -j"$(nproc)"
ctest --test-dir "$BUILD_DIR" --output-on-failure

echo "Linux build & native tests passed. Binary: $BUILD_DIR/koral_linux"
