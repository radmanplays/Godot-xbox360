#!/usr/bin/env bash
# Host syntax check of rasterizer_xbox360.cpp against the pinned Godot 3.5.3
# headers. Minimal xsdk declarations in tests/godot_compile_stubs stand in for
# the target SDK so host typing errors are caught without the PowerPC toolchain.
# This does not link, produce an XEX or validate target compiler behaviour.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GODOT_PIN="6c814135b69d4e703956bacc2073b4b179ff5a00"
CXX="${CXX:-c++}"
SOURCE="${GODOT_COMPILE_SOURCE:-${GODOT_SOURCE:-}}"
if [[ -z "$SOURCE" ]]; then
  CACHE_ROOT="${GODOT_COMPILE_CACHE:-${TMPDIR:-/tmp}}"
  SOURCE="$CACHE_ROOT/godot-xbox360-compile-source-$GODOT_PIN"
  if [[ ! -f "$SOURCE/.compile-ready" ]]; then
    command -v curl >/dev/null 2>&1 || {
      echo "error: curl is required to fetch the pinned Godot 3.5.3 headers." >&2
      exit 2
    }
    command -v tar >/dev/null 2>&1 || {
      echo "error: tar is required to extract the pinned Godot 3.5.3 headers." >&2
      exit 2
    }
    ARCHIVE="${SOURCE}.tar.gz"
    rm -rf "$SOURCE" "$ARCHIVE"
    mkdir -p "$SOURCE"
    curl -L --fail --silent --show-error \
      "https://codeload.github.com/godotengine/godot/tar.gz/$GODOT_PIN" \
      -o "$ARCHIVE"
    tar -xzf "$ARCHIVE" -C "$SOURCE" --strip-components=1
    rm -f "$ARCHIVE"
    touch "$SOURCE/.compile-ready"
  fi
fi
[[ -f "$SOURCE/core/object.h" && -f "$SOURCE/servers/visual_server.h" ]] || {
  echo "error: Godot 3.5.3 headers not found under: $SOURCE" >&2
  exit 2
}
if git -C "$SOURCE" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  ACTUAL_COMMIT="$(git -C "$SOURCE" rev-parse HEAD)"
  if [[ "$ACTUAL_COMMIT" != "$GODOT_PIN" && "${GODOT_ALLOW_UNPINNED:-0}" != "1" ]]; then
    echo "error: Godot source revision $ACTUAL_COMMIT does not match pinned $GODOT_PIN." >&2
    exit 3
  fi
else
  VERSION_FILE="$SOURCE/version.py"
  if [[ ! -f "$VERSION_FILE" ]] || \
      ! grep -Eq '^major[[:space:]]*=[[:space:]]*3$' "$VERSION_FILE" || \
      ! grep -Eq '^minor[[:space:]]*=[[:space:]]*5$' "$VERSION_FILE" || \
      ! grep -Eq '^patch[[:space:]]*=[[:space:]]*3$' "$VERSION_FILE"; then
    if [[ "${GODOT_ALLOW_UNPINNED:-0}" != "1" ]]; then
      echo "error: Godot headers at $SOURCE are not version 3.5.3." >&2
      exit 3
    fi
  fi
fi
command -v "$CXX" >/dev/null 2>&1 || {
  echo "error: C++ compiler not found: $CXX" >&2
  exit 2
}
"$CXX" -std=c++14 -fsyntax-only \
  -I "$ROOT_DIR/tests/godot_compile_stubs" \
  -I "$ROOT_DIR/tests/godot_compile_stubs/generated" \
  -I "$ROOT_DIR/godot-port/platform/xbox360" \
  -isystem "$SOURCE" \
  "$ROOT_DIR/godot-port/platform/xbox360/rasterizer_xbox360.cpp"
echo "Rasterizer host compile check passed against pinned Godot 3.5.3 headers."
echo "This does not build PowerPC code or produce an XEX."
