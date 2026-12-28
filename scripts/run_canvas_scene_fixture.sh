#!/usr/bin/env bash
# Run the end-to-end CanvasItem scene fixture through the custom Godot editor.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJECT_DIR="$ROOT_DIR/tests/godot_canvas_fixture"
GODOT_EDITOR="${GODOT_EDITOR:-}"
TIMEOUT_SECONDS="${GODOT_CANVAS_FIXTURE_TIMEOUT:-180}"

if [[ -z "$GODOT_EDITOR" || ! -x "$GODOT_EDITOR" ]]; then
  echo "Set GODOT_EDITOR to the executable custom Godot 3.5.3 host editor." >&2
  exit 2
fi
if ! command -v xvfb-run >/dev/null 2>&1; then
  echo "xvfb-run is required to run the CanvasItem scene fixture in CI." >&2
  exit 2
fi
if ! command -v timeout >/dev/null 2>&1; then
  echo "timeout (coreutils) is required to bound the CanvasItem scene fixture." >&2
  exit 2
fi
if [[ ! "$TIMEOUT_SECONDS" =~ ^[1-9][0-9]*$ ]]; then
  echo "GODOT_CANVAS_FIXTURE_TIMEOUT must be a positive number of seconds." >&2
  exit 2
fi

export DRI_PRIME=0
export LIBGL_ALWAYS_SOFTWARE="${LIBGL_ALWAYS_SOFTWARE:-1}"
export GALLIUM_DRIVER="${GALLIUM_DRIVER:-llvmpipe}"

echo "Running CanvasItem VisualServer scene fixture with Godot 3.5.3."
timeout -k 10 "$TIMEOUT_SECONDS" xvfb-run -a "$GODOT_EDITOR" \
  --path "$PROJECT_DIR" --audio-driver Dummy --no-window --verbose
