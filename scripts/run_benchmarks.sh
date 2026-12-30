#!/usr/bin/env bash
# Build and run the host CPU rasterizer microbenchmarks.
# These numbers are host-only and must not be reported as Xbox 360 FPS.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FRAMES="${1:-60}"
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT

c++ -O3 -DNDEBUG -std=c++11 -Wall -Wextra -Werror \
  -I "$ROOT_DIR/godot-port/platform/xbox360" \
  "$ROOT_DIR/tests/bench_software_3d.cpp" -o "$BUILD_DIR/bench_software_3d"
c++ -O3 -DNDEBUG -std=c++11 -Wall -Wextra -Werror \
  -I "$ROOT_DIR/godot-port/platform/xbox360" \
  "$ROOT_DIR/tests/bench_software_canvas.cpp" -o "$BUILD_DIR/bench_software_canvas"
c++ -O3 -DNDEBUG -std=c++11 -Wall -Wextra -Werror \
  -I "$ROOT_DIR/godot-port/platform/xbox360" \
  "$ROOT_DIR/tests/bench_texture_sampling.cpp" -o "$BUILD_DIR/bench_texture_sampling"

echo "[bench] software_3d ($FRAMES frames)"
"$BUILD_DIR/bench_software_3d" "$FRAMES"
echo "[bench] software_canvas ($FRAMES frames)"
"$BUILD_DIR/bench_software_canvas" "$FRAMES"
echo "[bench] nearest texture sampling ($FRAMES frames)"
"$BUILD_DIR/bench_texture_sampling" "$FRAMES"
