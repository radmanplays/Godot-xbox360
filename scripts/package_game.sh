#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
XEX="${GODOT_XEX:-$ROOT_DIR/godot-port/godot_xbox360.xex}"
PCK="${GODOT_PCK:-}"
OUT="${1:-$ROOT_DIR/dist}"

[[ -f "$XEX" ]] || { echo "Missing runtime XEX: $XEX (build it first)" >&2; exit 2; }
[[ -n "$PCK" && -f "$PCK" ]] || { echo "Set GODOT_PCK to a Godot 3.5 exported .pck file." >&2; exit 2; }
mkdir -p "$OUT"
cp "$XEX" "$OUT/godot_xbox360.xex"
cp "$PCK" "$OUT/godot_xbox360.pck"
printf 'Packaged title files:
  %s
  %s
' "$OUT/godot_xbox360.xex" "$OUT/godot_xbox360.pck"
printf 'Copy both files into the same Xbox 360 title folder.
'
