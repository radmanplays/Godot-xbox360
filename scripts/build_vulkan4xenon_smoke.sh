#!/usr/bin/env bash
# Build the standalone Vulkan4xenon device-adapter smoke XEX.
# Requires the pinned xsdk, PowerPC toolchain and Vulkan4xenon static library.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
XSDK_ROOT="${XSDK_ROOT:-}"
XSDK_TOOLCHAIN="${XSDK_TOOLCHAIN:-}"
V4X_ROOT="${V4X_ROOT:-}"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build/vulkan4xenon-smoke}"

if [[ -z "$XSDK_ROOT" || -z "$XSDK_TOOLCHAIN" || -z "$V4X_ROOT" ]]; then
  echo "Set XSDK_ROOT, XSDK_TOOLCHAIN and V4X_ROOT." >&2
  exit 2
fi
for required in \
  "$XSDK_ROOT/src/xsdk.ld" \
  "$XSDK_ROOT/build/libxsdk.a" \
  "$XSDK_ROOT/tools/elf2xex.py" \
  "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-g++" \
  "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-gcc" \
  "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-objdump" \
  "$V4X_ROOT/include/vulkan4xenon.h" \
  "$V4X_ROOT/third_party/vulkan-headers/include/vulkan/vulkan.h" \
  "$V4X_ROOT/build/libvulkan4xenon.a"; do
  test -e "$required" || { echo "Missing required build input: $required" >&2; exit 2; }
done

CXX="$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-g++"
CC="$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-gcc"
OBJDUMP="$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-objdump"
ARFLAGS="-mcpu=cell -fno-pic -O2 -Wall -Wextra -Werror"
INCLUDES=(
  -I"$ROOT_DIR/godot-port/platform/xbox360"
  -I"$V4X_ROOT/include"
  -I"$V4X_ROOT/third_party/vulkan-headers/include"
  -I"$XSDK_ROOT/include"
)
"$CXX" -dumpmachine | grep -Fx powerpc-xsdk-elf
mkdir -p "$BUILD_DIR"

"$CXX" $ARFLAGS -std=gnu++11 "${INCLUDES[@]}" \
  -c "$ROOT_DIR/godot-port/platform/xbox360/vulkan4xenon_gpu_device.cpp" \
  -o "$BUILD_DIR/vulkan4xenon_gpu_device.o"
"$CC" $ARFLAGS -std=gnu17 "${INCLUDES[@]}" \
  -c "$ROOT_DIR/godot-port/platform/xbox360/vulkan4xenon_smoke_shaders.c" \
  -o "$BUILD_DIR/vulkan4xenon_smoke_shaders.o"
"$CXX" $ARFLAGS -std=gnu++11 "${INCLUDES[@]}" \
  -c "$ROOT_DIR/tests/xbox360_vulkan4xenon_smoke.cpp" \
  -o "$BUILD_DIR/xbox360_vulkan4xenon_smoke.o"

"$CXX" -mcpu=cell -fno-pic -static -nostdlib -T "$XSDK_ROOT/src/xsdk.ld" \
  -Wl,-Map,"$BUILD_DIR/xbox360_vulkan4xenon_smoke.map" \
  -o "$BUILD_DIR/xbox360_vulkan4xenon_smoke.elf" \
  "$BUILD_DIR/xbox360_vulkan4xenon_smoke.o" \
  "$BUILD_DIR/vulkan4xenon_gpu_device.o" \
  "$BUILD_DIR/vulkan4xenon_smoke_shaders.o" \
  -Wl,--start-group \
  "$V4X_ROOT/build/libvulkan4xenon.a" \
  "$XSDK_ROOT/build/libxsdk.a" \
  -lstdc++ -lc -lm -lgcc \
  -Wl,--end-group

"$OBJDUMP" -d "$BUILD_DIR/xbox360_vulkan4xenon_smoke.elf" | \
  python3 "$XSDK_ROOT/tools/xenia_scan.py"
python3 "$XSDK_ROOT/tools/elf2xex.py" \
  --title-id 474F4433 \
  --title-name "Godot Vulkan4xenon Smoke" \
  --version 0.1.0.0 \
  "$BUILD_DIR/xbox360_vulkan4xenon_smoke.elf" \
  "$BUILD_DIR/xbox360_vulkan4xenon_smoke.xex"

test -s "$BUILD_DIR/xbox360_vulkan4xenon_smoke.xex"
echo "[vulkan4xenon] built $BUILD_DIR/xbox360_vulkan4xenon_smoke.xex"
