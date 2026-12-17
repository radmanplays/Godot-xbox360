#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GODOT_SOURCE="${GODOT_SOURCE:-}"
XSDK_ROOT="${XSDK_ROOT:-$HOME/xsdk}"
XSDK_TOOLCHAIN="${XSDK_TOOLCHAIN:-$HOME/xsdk-gcc}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}"
fail() { echo "error: $*" >&2; exit 2; }
[[ -n "$GODOT_SOURCE" && -f "$GODOT_SOURCE/SConstruct" ]] || fail "Set GODOT_SOURCE to a Godot 3.5.3 source checkout."
[[ -f "$GODOT_SOURCE/platform/xbox360/detect.py" ]] || fail "Port not installed. Run scripts/install_godot_port.sh first."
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
[[ -f "$XSDK_ROOT/build/libxsdk.a" ]] || fail "xsdk library missing: $XSDK_ROOT/build/libxsdk.a"
[[ -f "$XSDK_ROOT/src/xsdk.ld" ]] || fail "xsdk linker script missing: $XSDK_ROOT/src/xsdk.ld"
[[ -f "$XSDK_ROOT/tools/elf2xex.py" ]] || fail "xsdk XEX packer missing: $XSDK_ROOT/tools/elf2xex.py"
for tool in gcc g++ ar ranlib; do
  [[ -x "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-$tool" ]] || fail "xsdk toolchain is missing executable $tool under $XSDK_TOOLCHAIN"
done
TARGET_TRIPLE="$("$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-g++" -dumpmachine)" || fail "Unable to query xsdk compiler target."
[[ "$TARGET_TRIPLE" == "powerpc-xsdk-elf" ]] || fail "Expected powerpc-xsdk-elf compiler, got '$TARGET_TRIPLE'."
command -v scons >/dev/null 2>&1 || fail "SCons is required on the host."
export XSDK_ROOT XSDK_TOOLCHAIN
cd "$GODOT_SOURCE"
scons platform=xbox360 target=release -j"$JOBS"
[[ -f "$GODOT_SOURCE/bin/godot_xbox360.xex" ]] || fail "SCons finished without bin/godot_xbox360.xex; inspect the SCons output."
cp "$GODOT_SOURCE/bin/godot_xbox360.xex" "$ROOT_DIR/godot-port/godot_xbox360.xex"
echo "Built runtime XEX: $ROOT_DIR/godot-port/godot_xbox360.xex"
if [[ -n "${GODOT_PCK:-}" ]]; then
  GODOT_XEX="$ROOT_DIR/godot-port/godot_xbox360.xex" \
    GODOT_PCK="$GODOT_PCK" \
    bash "$ROOT_DIR/scripts/package_game.sh" "$ROOT_DIR/dist"
fi
echo "NOTICE: This build uses experimental CPU 2D and basic 3D renderers; Xenos-accelerated draws, viewport targets, shaders and many CanvasItem/3D features are unsupported."
