#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="${1:-$ROOT_DIR/third_party/godot-3.5.3}"
PINNED_COMMIT="6c814135b69d4e703956bacc2073b4b179ff5a00"

if [[ -e "$DEST" ]]; then
  echo "Refusing to overwrite existing destination: $DEST" >&2
  exit 2
fi
command -v git >/dev/null 2>&1 || { echo "git is required" >&2; exit 2; }
mkdir -p "$(dirname "$DEST")"
git clone --depth 1 --branch 3.5.3-stable https://github.com/godotengine/godot.git "$DEST"
ACTUAL_COMMIT="$(git -C "$DEST" rev-parse HEAD)"
if [[ "$ACTUAL_COMMIT" != "$PINNED_COMMIT" ]]; then
  echo "Unexpected Godot source revision: $ACTUAL_COMMIT (expected $PINNED_COMMIT)" >&2
  exit 3
fi
echo "Pinned Godot 3.5.3 source is ready at: $DEST"
