#!/usr/bin/env bash
# Install the matching Xbox 360 templates from a no-.tpz editor bundle.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUNDLE_DIR="${1:-}"
GODOT_EDITOR="${2:-${GODOT_EDITOR:-}}"
TEMPLATE_VERSION="3.5.3.stable"

usage() {
  cat <<'EOF'
Usage: scripts/install_editor_bundle.sh <bundle-dir> [godot-editor]

Copies templates/<version>/xbox360_debug.xex and xbox360_release.xex from an
unpacked release bundle into the Godot 3.5.3 template directory:
  $XDG_DATA_HOME/godot/templates/3.5.3.stable   (Linux default)
Creates a launcher next to the bundle when a custom editor binary is supplied.
EOF
}

[[ -n "$BUNDLE_DIR" ]] || { usage >&2; exit 2; }
[[ -d "$BUNDLE_DIR" ]] || { echo "error: bundle directory not found: $BUNDLE_DIR" >&2; exit 2; }
TEMPLATE_SRC="$BUNDLE_DIR/templates/$TEMPLATE_VERSION"
[[ -f "$TEMPLATE_SRC/xbox360_debug.xex" && -f "$TEMPLATE_SRC/xbox360_release.xex" ]] || {
  echo "error: bundle is missing templates/$TEMPLATE_VERSION/xbox360_*.xex" >&2
  exit 2
}
if command -v sha256sum >/dev/null 2>&1 && [[ -f "$BUNDLE_DIR/SHA256SUMS" ]]; then
  (cd "$BUNDLE_DIR" && sha256sum -c SHA256SUMS >/dev/null) || {
    echo "error: bundle checksum verification failed" >&2
    exit 3
  }
fi

DATA_HOME="${XDG_DATA_HOME:-$HOME/.local/share}"
TEMPLATE_DEST="$DATA_HOME/godot/templates/$TEMPLATE_VERSION"
mkdir -p "$TEMPLATE_DEST"
cp "$TEMPLATE_SRC/xbox360_debug.xex" "$TEMPLATE_DEST/xbox360_debug.xex"
cp "$TEMPLATE_SRC/xbox360_release.xex" "$TEMPLATE_DEST/xbox360_release.xex"
printf 'Installed templates into: %s\n' "$TEMPLATE_DEST"

if [[ -n "$GODOT_EDITOR" ]]; then
  [[ -x "$GODOT_EDITOR" || -f "$GODOT_EDITOR" ]] || { echo "error: editor binary not found: $GODOT_EDITOR" >&2; exit 2; }
  chmod +x "$GODOT_EDITOR" 2>/dev/null || true
  printf 'Custom editor: %s\n' "$GODOT_EDITOR"
fi
printf 'No .tpz package is needed; the editor finds the matching templates in the directory above.\n'
