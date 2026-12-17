#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
XSDK_ROOT="${XSDK_ROOT:-$HOME/xsdk}"
XSDK_TOOLCHAIN="${XSDK_TOOLCHAIN:-$HOME/xsdk-gcc}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}"

fail() { printf 'error: %s\n' "$*" >&2; exit 1; }

[[ -d "$XSDK_ROOT" ]] || fail "xsdk checkout not found at '$XSDK_ROOT'. Set XSDK_ROOT."
[[ -f "$XSDK_ROOT/cmake/xsdk.cmake" ]] || fail "'$XSDK_ROOT' does not look like an xsdk checkout (missing cmake/xsdk.cmake)."
[[ -f "$XSDK_ROOT/src/xsdk.ld" ]] || fail "xsdk linker script missing under '$XSDK_ROOT'."
[[ -f "$XSDK_ROOT/tools/elf2xex.py" ]] || fail "xsdk XEX packer missing under '$XSDK_ROOT'."
[[ -f "$XSDK_ROOT/build/libxsdk.a" ]] || fail "'$XSDK_ROOT/build/libxsdk.a' not found. Build xsdk first (make -C '$XSDK_ROOT')."
for tool in gcc g++ ar ranlib; do
    [[ -x "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-$tool" ]] || fail "xsdk toolchain is missing executable $tool under '$XSDK_TOOLCHAIN'. Build it using xsdk's docs/GETTING_STARTED.md."
done
TARGET_TRIPLE="$("$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-g++" -dumpmachine)" || fail "Unable to query xsdk compiler target."
[[ "$TARGET_TRIPLE" == "powerpc-xsdk-elf" ]] || fail "Expected powerpc-xsdk-elf compiler, got '$TARGET_TRIPLE'."

command -v cmake >/dev/null 2>&1 || fail "CMake is required."
command -v ninja >/dev/null 2>&1 || fail "Ninja is required."

BUILD_DIR="$ROOT_DIR/bootstrap/build"
cmake -S "$ROOT_DIR/bootstrap" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$XSDK_ROOT/cmake/xsdk.cmake" \
    -DXSDK_TOOLCHAIN="$XSDK_TOOLCHAIN" \
    -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --parallel "$JOBS"

XEX="$BUILD_DIR/godot_xbox360_bootstrap.xex"
[[ -f "$XEX" ]] || fail "Build completed but expected XEX was not created: $XEX"
printf '\nBuilt: %s\n' "$XEX"
printf 'This is an xsdk bootstrap test title, not a Godot runtime.\n'
