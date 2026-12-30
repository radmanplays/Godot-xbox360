#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GODOT_SOURCE="${GODOT_SOURCE:-}"
XSDK_ROOT="${XSDK_ROOT:-$HOME/xsdk}"
XSDK_TOOLCHAIN="${XSDK_TOOLCHAIN:-$HOME/xsdk-gcc}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}"
GODOT_BUILD_TARGET="${GODOT_BUILD_TARGET:-release}"
XBOX360_XEX_NAME="${XBOX360_XEX_NAME:-godot_xbox360.xex}"
XBOX360_TITLE_ID="${XBOX360_TITLE_ID:-474F4432}"
XBOX360_TITLE_NAME="${XBOX360_TITLE_NAME:-Godot Xbox 360}"
XBOX360_TITLE_VERSION="${XBOX360_TITLE_VERSION:-0.1.0.0}"
fail() { echo "error: $*" >&2; exit 2; }
[[ -n "$GODOT_SOURCE" && -f "$GODOT_SOURCE/SConstruct" ]] || fail "Set GODOT_SOURCE to a Godot 3.5.3 source checkout."
[[ "$GODOT_BUILD_TARGET" == "debug" || "$GODOT_BUILD_TARGET" == "release" ]] || fail "GODOT_BUILD_TARGET must be debug or release."
[[ "$XBOX360_XEX_NAME" =~ ^[A-Za-z0-9._-]+\.xex$ ]] || fail "XBOX360_XEX_NAME must be a plain .xex filename."
[[ -f "$GODOT_SOURCE/platform/xbox360/detect.py" ]] || fail "Port not installed. Run scripts/install_godot_port.sh first."
python3 "$ROOT_DIR/godot-port/platform/xbox360/title_metadata.py" \
  "$XBOX360_TITLE_ID" "$XBOX360_TITLE_NAME" "$XBOX360_TITLE_VERSION" || \
  fail "Invalid XEX title metadata."
PINNED_COMMIT="6c814135b69d4e703956bacc2073b4b179ff5a00"
if git -C "$GODOT_SOURCE" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  ACTUAL_COMMIT="$(git -C "$GODOT_SOURCE" rev-parse HEAD)"
  [[ "$ACTUAL_COMMIT" == "$PINNED_COMMIT" || "${GODOT_ALLOW_UNPINNED:-0}" == "1" ]] || fail "Expected Godot 3.5.3 commit $PINNED_COMMIT, found $ACTUAL_COMMIT (set GODOT_ALLOW_UNPINNED=1 to override)."
else
  VERSION_FILE="$GODOT_SOURCE/version.py"
  if [[ ! -f "$VERSION_FILE" ]] || \
      ! grep -Eq '^major[[:space:]]*=[[:space:]]*3$' "$VERSION_FILE" || \
      ! grep -Eq '^minor[[:space:]]*=[[:space:]]*5$' "$VERSION_FILE" || \
      ! grep -Eq '^patch[[:space:]]*=[[:space:]]*3$' "$VERSION_FILE"; then
    [[ "${GODOT_ALLOW_UNPINNED:-0}" == "1" ]] || fail "Expected a Godot 3.5.3 source tree (set GODOT_ALLOW_UNPINNED=1 only for an intentional port)."
  fi
fi
[[ -f "$XSDK_ROOT/Makefile" && -f "$XSDK_ROOT/src/audio.c" ]] || fail "xsdk source checkout with Makefile and src/audio.c is required: $XSDK_ROOT"
for tool in gcc g++ ar ranlib; do
  [[ -x "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-$tool" ]] || fail "xsdk toolchain is missing executable $tool under $XSDK_TOOLCHAIN"
done
command -v make >/dev/null 2>&1 || fail "make is required to rebuild the patched xsdk runtime."
python3 "$ROOT_DIR/scripts/patch_xsdk_audio.py" --root "$XSDK_ROOT"
python3 "$ROOT_DIR/scripts/patch_xsdk_fatx_paths.py" --root "$XSDK_ROOT"
make -C "$XSDK_ROOT" -j"$JOBS" build/libxsdk.a TOOLCHAIN="$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-"
[[ -f "$XSDK_ROOT/build/libxsdk.a" ]] || fail "xsdk library missing after patched rebuild: $XSDK_ROOT/build/libxsdk.a"
[[ -f "$XSDK_ROOT/src/xsdk.ld" ]] || fail "xsdk linker script missing: $XSDK_ROOT/src/xsdk.ld"
[[ -f "$XSDK_ROOT/tools/elf2xex.py" ]] || fail "xsdk XEX packer missing: $XSDK_ROOT/tools/elf2xex.py"
TARGET_TRIPLE="$("$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-g++" -dumpmachine)" || fail "Unable to query xsdk compiler target."
[[ "$TARGET_TRIPLE" == "powerpc-xsdk-elf" ]] || fail "Expected powerpc-xsdk-elf compiler, got '$TARGET_TRIPLE'."
command -v scons >/dev/null 2>&1 || fail "SCons is required on the host."
export XSDK_ROOT XSDK_TOOLCHAIN XBOX360_XEX_NAME XBOX360_TITLE_ID XBOX360_TITLE_NAME XBOX360_TITLE_VERSION
cd "$GODOT_SOURCE"
scons platform=xbox360 target="$GODOT_BUILD_TARGET" -j"$JOBS"
[[ -f "$GODOT_SOURCE/bin/$XBOX360_XEX_NAME" ]] || fail "SCons finished without bin/$XBOX360_XEX_NAME; inspect the SCons output."
cp "$GODOT_SOURCE/bin/$XBOX360_XEX_NAME" "$ROOT_DIR/godot-port/$XBOX360_XEX_NAME"
echo "Built $GODOT_BUILD_TARGET XEX template: $ROOT_DIR/godot-port/$XBOX360_XEX_NAME"
if [[ -n "${GODOT_PCK:-}" ]]; then
  GODOT_XEX="$ROOT_DIR/godot-port/$XBOX360_XEX_NAME" \
    GODOT_PCK="$GODOT_PCK" \
    bash "$ROOT_DIR/scripts/package_game.sh" "$ROOT_DIR/dist"
fi
python3 "$ROOT_DIR/scripts/write_build_manifest.py" \
  "$ROOT_DIR/godot-port/$XBOX360_XEX_NAME" "$GODOT_SOURCE" "$XSDK_ROOT" \
  "$GODOT_BUILD_TARGET" "$XBOX360_TITLE_ID" "$XBOX360_TITLE_NAME" "$XBOX360_TITLE_VERSION"
python3 "$ROOT_DIR/scripts/verify_build_manifest.py" "$ROOT_DIR/godot-port/$XBOX360_XEX_NAME"
echo "NOTICE: This build uses a hybrid CPU/Xenos renderer. The Xenos path currently accepts opaque, untextured 3D triangles only; CPU rasterization is skipped on those frames, and GPU textures/materials, shader bodies, CanvasItems, advanced targets and many 3D features remain unsupported. No speedup or hardware correctness is claimed."
