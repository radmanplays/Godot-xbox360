#!/usr/bin/env bash
# Run the Godot reference project's self-test scene and compile a PCK.
# Requires a Godot 3.5.3 binary (headless or full) and export templates.
# Example: GODOT_BIN=/path/to/Godot_v3.5.3-stable_linux_headless.64 \
#          bash scripts/run_demo_showcase.sh
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GODOT_BIN="${GODOT_BIN:-}"
PROJECT_DIR="$ROOT_DIR/godot-demo"
BUILD_DIR="$PROJECT_DIR/build"
PACK="$BUILD_DIR/showcase.pck"
SCENE="res://scenes/Showcase.tscn"

if [[ -z "$GODOT_BIN" || ! -x "$GODOT_BIN" ]]; then
  echo "Set GODOT_BIN to a Godot 3.5.3 executable." >&2
  exit 2
fi

echo "[demo] importing project resources"
"$GODOT_BIN" --path "$PROJECT_DIR" --editor --quit

echo "[demo] running the showcase self-test from source"
OUTPUT="$(mktemp)"
trap 'rm -f "$OUTPUT"' EXIT
"$GODOT_BIN" --path "$PROJECT_DIR" "$SCENE" 2>&1 | tee "$OUTPUT"
grep -q "SHOWCASE SUMMARY: .* 0 failures" "$OUTPUT" || {
  echo "demo showcase self-test reported failures" >&2
  exit 1
}

echo "[demo] exporting the project PCK"
mkdir -p "$BUILD_DIR"
"$GODOT_BIN" --path "$PROJECT_DIR" --export-pack "Linux/X11" "$PACK"
test -s "$PACK"

echo "[demo] running the showcase self-test from the exported PCK"
PACK_OUTPUT="$(mktemp)"
trap 'rm -f "$OUTPUT" "$PACK_OUTPUT"' EXIT
"$GODOT_BIN" --main-pack "$PACK" "$SCENE" 2>&1 | tee "$PACK_OUTPUT"
grep -q "SHOWCASE SUMMARY: .* 0 failures" "$PACK_OUTPUT" || {
  echo "demo showcase self-test failed from the exported PCK" >&2
  exit 1
}

echo "[demo] showcase self-test passed from source and from the exported PCK"
