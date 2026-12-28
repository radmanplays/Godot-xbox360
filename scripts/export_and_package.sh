#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJECT_DIR="${1:-}"
PRESET_NAME="${2:-}"
OUT_DIR="${3:-$ROOT_DIR/dist}"
GODOT_EDITOR="${GODOT_EDITOR:-godot}"
GODOT_XEX="${GODOT_XEX:-$ROOT_DIR/godot-port/godot_xbox360.xex}"

fail() { printf 'error: %s\n' "$*" >&2; exit 2; }
echo 'warning: deprecated; use the Xbox 360 export preset in the editor.' >&2

[[ -n "$PROJECT_DIR" && -n "$PRESET_NAME" ]] || fail "Usage: scripts/export_and_package.sh <project-dir> <existing-export-preset-name> [output-dir]"
[[ -f "$PROJECT_DIR/project.godot" ]] || fail "No project.godot found in project directory: $PROJECT_DIR"
[[ -f "$GODOT_XEX" && -s "$GODOT_XEX" ]] || fail "Missing/non-empty Xbox 360 runtime XEX: $GODOT_XEX (build it first)."
command -v "$GODOT_EDITOR" >/dev/null 2>&1 || fail "Godot editor binary not found: $GODOT_EDITOR"
mkdir -p "$OUT_DIR"
OUT_DIR="$(cd "$OUT_DIR" && pwd)"
TEMP_DIR="$(mktemp -d "$OUT_DIR/.godot-pck-export.XXXXXX")"
cleanup() { rm -rf "$TEMP_DIR"; }
trap cleanup EXIT

PCK="$TEMP_DIR/exported.pck"
PROJECT_DIR="$(cd "$PROJECT_DIR" && pwd)"

printf 'Exporting project pack with preset: %s\n' "$PRESET_NAME"
"$GODOT_EDITOR" --no-window --path "$PROJECT_DIR" --export-pack "$PRESET_NAME" "$PCK"
[[ -f "$PCK" && -s "$PCK" ]] || fail "Godot did not create a non-empty PCK at: $PCK"

GODOT_XEX="$GODOT_XEX" GODOT_PCK="$PCK" bash "$ROOT_DIR/scripts/package_game.sh" "$OUT_DIR"
printf 'Ready for console transfer: %s/godot_xbox360.xex and %s/godot_xbox360.pck\n' "$OUT_DIR" "$OUT_DIR"
printf 'Note: this exports the PCK using an existing Godot 3.5 editor preset; it does not add a native Xbox 360 preset to the editor.\n'
