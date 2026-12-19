#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GODOT_SOURCE="${GODOT_SOURCE:-}"
if [[ -z "$GODOT_SOURCE" ]]; then
  echo "Set GODOT_SOURCE to a Godot 3.5.3 source checkout." >&2
  exit 2
fi
[[ -f "$GODOT_SOURCE/SConstruct" ]] || { echo "Not a Godot source tree: $GODOT_SOURCE" >&2; exit 2; }
[[ -d "$GODOT_SOURCE/platform" ]] || { echo "Missing platform/ in $GODOT_SOURCE" >&2; exit 2; }
PINNED_COMMIT="6c814135b69d4e703956bacc2073b4b179ff5a00"
if git -C "$GODOT_SOURCE" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  ACTUAL_COMMIT="$(git -C "$GODOT_SOURCE" rev-parse HEAD)"
  if [[ "$ACTUAL_COMMIT" != "$PINNED_COMMIT" && "${GODOT_ALLOW_UNPINNED:-0}" != "1" ]]; then
    echo "Expected Godot 3.5.3 commit $PINNED_COMMIT, found $ACTUAL_COMMIT." >&2
    echo "Set GODOT_ALLOW_UNPINNED=1 only if you are intentionally porting another revision." >&2
    exit 3
  fi
else
  VERSION_FILE="$GODOT_SOURCE/version.py"
  if [[ ! -f "$VERSION_FILE" ]] || \
      ! grep -Eq '^major[[:space:]]*=[[:space:]]*3$' "$VERSION_FILE" || \
      ! grep -Eq '^minor[[:space:]]*=[[:space:]]*5$' "$VERSION_FILE" || \
      ! grep -Eq '^patch[[:space:]]*=[[:space:]]*3$' "$VERSION_FILE"; then
    if [[ "${GODOT_ALLOW_UNPINNED:-0}" != "1" ]]; then
      echo "Expected a Godot 3.5.3 source tree." >&2
      echo "Set GODOT_ALLOW_UNPINNED=1 only if you are intentionally porting another revision." >&2
      exit 3
    fi
  fi
fi
TARGET="$GODOT_SOURCE/platform/xbox360"
if [[ -e "$TARGET" ]]; then
  echo "Refusing to overwrite existing path: $TARGET" >&2
  exit 2
fi
cp -a "$ROOT_DIR/godot-port/platform/xbox360" "$TARGET"
python3 "$ROOT_DIR/scripts/patch_godot_xbox360.py" "$GODOT_SOURCE"
echo "Installed Xbox 360 port files and applied Godot 3.5.3 xsdk compatibility patches to: $GODOT_SOURCE"
echo "Next: run scripts/build_godot_port.sh with GODOT_SOURCE set."
