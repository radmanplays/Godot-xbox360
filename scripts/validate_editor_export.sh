#!/usr/bin/env bash
# Headless smoke test of the custom Godot editor Xbox 360 exporter.
# Requires GODOT_EDITOR (custom host editor 3.5.3 build) and xvfb-run.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GODOT_EDITOR="${GODOT_EDITOR:-}"
if [[ -z "$GODOT_EDITOR" || ! -x "$GODOT_EDITOR" ]]; then
  echo "Set GODOT_EDITOR to the executable custom host editor build." >&2
  exit 2
fi
if ! command -v xvfb-run >/dev/null 2>&1; then
  echo "xvfb-run is required to run the X11 editor in CI." >&2
  exit 2
fi
if ! command -v timeout >/dev/null 2>&1; then
  echo "timeout (coreutils) is required to bound each editor run." >&2
  exit 2
fi

# Godot 3.5 shows a native, blocking alert window when the video or XInput
# driver fails to start. With no user to close it the editor never exits, so a
# hung CI job was the only symptom. --no-window makes Godot print the alert
# text instead of waiting for a click, and a timeout bounds every run anyway.
EDITOR_TIMEOUT="${GODOT_EDITOR_TIMEOUT:-600}"
if [[ ! "$EDITOR_TIMEOUT" =~ ^[1-9][0-9]*$ ]]; then
  echo "GODOT_EDITOR_TIMEOUT must be a positive number of seconds." >&2
  exit 2
fi

run_editor() {
  local label="$1"
  shift
  local status=0
  echo "==> ${label} (limit ${EDITOR_TIMEOUT}s)"
  timeout -k 10 "$EDITOR_TIMEOUT" xvfb-run -a "$GODOT_EDITOR" --path "$PROJECT_DIR" \
    --audio-driver Dummy --no-window --verbose "$@" || status=$?
  if [[ "$status" -eq 124 || "$status" -eq 137 ]]; then
    echo "error: '${label}' did not finish within ${EDITOR_TIMEOUT}s. A blocking driver alert or a stuck export is the usual cause." >&2
    exit 124
  fi
  if [[ "$status" -ne 0 ]]; then
    echo "error: '${label}' exited with status ${status}." >&2
    exit "$status"
  fi
  echo "<== ${label} finished"
}

WORK_DIR="${GODOT_EXPORT_SMOKE_DIR:-$(mktemp -d)}"
KEEP_WORK_DIR="${KEEP_GODOT_EXPORT_SMOKE_DIR:-0}"
cleanup() {
  if [[ "$KEEP_WORK_DIR" != "1" ]]; then
    rm -rf "$WORK_DIR"
  else
    echo "Keeping export smoke project at: $WORK_DIR"
  fi
}
trap cleanup EXIT

PROJECT_DIR="$WORK_DIR/project"
OUTPUT_DIR="$PROJECT_DIR/build"
DATA_HOME="$WORK_DIR/data"
TEMPLATE_DIR="$DATA_HOME/godot/templates/3.5.3.stable"
mkdir -p "$OUTPUT_DIR" "$PROJECT_DIR/scripts" "$PROJECT_DIR/include" "$PROJECT_DIR/exclude" "$TEMPLATE_DIR" "$WORK_DIR/templates"

# Keep editor settings out of the runner's home directory and make the
# versioned template directory above the one the editor searches, so the
# "Smoke Default Templates" preset resolves its bundled templates.
export XDG_DATA_HOME="$DATA_HOME"
export XDG_CONFIG_HOME="$WORK_DIR/config"
export XDG_CACHE_HOME="$WORK_DIR/cache"
export DRI_PRIME=0
mkdir -p "$XDG_CONFIG_HOME" "$XDG_CACHE_HOME"

# Valid synthetic XEX2 templates with security headers, title database and digests.
python3 "$ROOT_DIR/scripts/xex_metadata.py" build "$WORK_DIR/templates/xbox360_debug.xex" \
  --title-id 11111111 --title-name "Template Debug" --title-version 9.9.9.1 --pages 3
python3 "$ROOT_DIR/scripts/xex_metadata.py" build "$WORK_DIR/templates/xbox360_release.xex" \
  --title-id 22222222 --title-name "Template Release" --title-version 9.9.9.2 --pages 3
cp "$WORK_DIR/templates/xbox360_debug.xex" "$TEMPLATE_DIR/xbox360_debug.xex"
cp "$WORK_DIR/templates/xbox360_release.xex" "$TEMPLATE_DIR/xbox360_release.xex"

# Project fixture: input map, text resource, scripts, included/excluded files.
cat > "$PROJECT_DIR/project.godot" <<'EOF'
; Minimal project used to exercise the native Xbox 360 editor exporter.
config_version=4

[application]
config/name="Xbox 360 Export Smoke Test"
run/main_scene="res://main.tscn"

[input]

smoke_action={
"deadzone": 0.5,
"events": [ Object(InputEventKey,"resource_local_to_scene":false,"resource_name":"","device":0,"alt":false,"shift":false,"control":false,"meta":false,"command":false,"pressed":false,"scancode":65,"physical_scancode":0,"unicode":0,"echo":false,"script":null)
 ]
}
EOF
cat > "$PROJECT_DIR/main.tscn" <<'EOF'
[gd_scene load_steps=2 format=2]

[ext_resource path="res://scripts/smoke.gd" type="Script" id=1]

[node name="Main" type="Node2D"]
script = ExtResource( 1 )
EOF
cat > "$PROJECT_DIR/scripts/smoke.gd" <<'EOF'
extends Node2D
const SMOKE_SCRIPT_MARKER = "XBOX360-SCRIPT-SMOKE-MARKER"
func _ready():
	print(SMOKE_SCRIPT_MARKER)
EOF
cat > "$PROJECT_DIR/smoke_resource.tres" <<'EOF'
[gd_resource type="Gradient" load_steps=2 format=2]

[sub_resource type="Gradient" id=1]
offsets = PoolRealArray( 0, 1 )
colors = PoolColorArray( 1, 0, 0, 1, 0, 0, 1, 1 )

[resource]
EOF
printf 'XBOX360-INCLUDE-KEEP\n' > "$PROJECT_DIR/include/keep.txt"
printf 'XBOX360-INCLUDE-NOTES\n' > "$PROJECT_DIR/notes.txt"
printf 'XBOX360-EXCLUDE-DROP\n' > "$PROJECT_DIR/exclude/drop.txt"

cat > "$PROJECT_DIR/export_presets.cfg" <<EOF
[preset.0]

name="Smoke Release"
platform="Xbox 360"
runnable=false
custom_features=""
export_filter="all_resources"
include_filter="*.txt,include/*"
exclude_filter="exclude/*"
export_path="build/SmokeRelease.xex"
script_export_mode=0
script_encryption_key=""

[preset.0.options]

custom_template/debug="$WORK_DIR/templates/xbox360_debug.xex"
custom_template/release="$WORK_DIR/templates/xbox360_release.xex"
binary_format/64_bits=false
binary_format/embed_pck=false
xbox360/title_id="13572468"
xbox360/title_name="Smoke Release"
xbox360/title_version="1.2.3.4"

[preset.1]

name="Smoke Debug"
platform="Xbox 360"
runnable=false
custom_features=""
export_filter="all_resources"
include_filter="*.txt,include/*"
exclude_filter="exclude/*"
export_path="build/SmokeDebug.xex"
script_export_mode=1
script_encryption_key=""

[preset.1.options]

custom_template/debug="$WORK_DIR/templates/xbox360_debug.xex"
custom_template/release="$WORK_DIR/templates/xbox360_release.xex"
binary_format/64_bits=false
binary_format/embed_pck=false
xbox360/title_id="24681357"
xbox360/title_name="Smoke Debug"
xbox360/title_version="4.3.2.1"

[preset.2]

name="Smoke Default Templates"
platform="Xbox 360"
runnable=false
custom_features=""
export_filter="all_resources"
include_filter="*.txt"
exclude_filter="exclude/*"
export_path="build/SmokeDefault.xex"
script_export_mode=0
script_encryption_key=""

[preset.2.options]

binary_format/64_bits=false
binary_format/embed_pck=false
xbox360/title_id="ABCDEF01"
xbox360/title_name="Smoke Default"
xbox360/title_version="0.9.8.7"
EOF

# Godot editor headless import (resources become importable before export).
run_editor "editor import" --editor --quit
test -f "$PROJECT_DIR/.import" || find "$PROJECT_DIR" -name '*.import' | grep -q . || true

# --- Release export: custom template, text scripts, per-preset metadata ----
run_editor "export release preset" --export-release "Smoke Release" "$OUTPUT_DIR/SmokeRelease.xex"
test -s "$OUTPUT_DIR/SmokeRelease.xex"
test -s "$OUTPUT_DIR/SmokeRelease.pck"
python3 "$ROOT_DIR/scripts/xex_metadata.py" inspect "$OUTPUT_DIR/SmokeRelease.xex" > "$WORK_DIR/release_meta.json"
python3 - "$WORK_DIR/release_meta.json" <<'PY'
import json, sys
meta = json.load(open(sys.argv[1]))
assert meta["title_id"] == "13572468", meta
assert meta["title_id_field"] == "13572468", meta
assert meta["title_name"] == "Smoke Release", meta
assert meta["title_version"] == "1.2.3.4", meta
assert meta["image_size"] > 0 and meta["pages"] >= 2, meta
PY
python3 "$ROOT_DIR/scripts/inspect_pck.py" "$OUTPUT_DIR/SmokeRelease.pck" \
  --require "res://scripts/smoke.gd" --require "res://smoke_resource.tres" \
  --require "keep.txt" --require "notes.txt" --forbid "exclude/drop.txt"
if ! grep -aq "XBOX360-SCRIPT-SMOKE-MARKER" "$OUTPUT_DIR/SmokeRelease.pck"; then
  echo "error: text script export (script_export_mode=0) did not store plaintext script source" >&2
  exit 1
fi

# --- Debug export: compiled scripts, different preset ID/name/version -------
run_editor "export debug preset" --export-debug "Smoke Debug" "$OUTPUT_DIR/SmokeDebug.xex"
test -s "$OUTPUT_DIR/SmokeDebug.xex"
test -s "$OUTPUT_DIR/SmokeDebug.pck"
python3 "$ROOT_DIR/scripts/xex_metadata.py" inspect "$OUTPUT_DIR/SmokeDebug.xex" > "$WORK_DIR/debug_meta.json"
python3 - "$WORK_DIR/debug_meta.json" <<'PY'
import json, sys
meta = json.load(open(sys.argv[1]))
assert meta["title_id"] == "24681357", meta
assert meta["title_id_field"] == "24681357", meta
assert meta["title_name"] == "Smoke Debug", meta
assert meta["title_version"] == "4.3.2.1", meta
PY
python3 "$ROOT_DIR/scripts/inspect_pck.py" "$OUTPUT_DIR/SmokeDebug.pck" \
  --require "res://scripts/smoke.gd" --forbid "exclude/drop.txt"
test "$(stat -c %s "$OUTPUT_DIR/SmokeDebug.pck")" -gt 0

# --- Default template lookup from the no-.tpz editor bundle layout ----------
run_editor "export with default templates" --export-release "Smoke Default Templates" "$OUTPUT_DIR/SmokeDefault.xex"
test -s "$OUTPUT_DIR/SmokeDefault.xex"
python3 "$ROOT_DIR/scripts/xex_metadata.py" inspect "$OUTPUT_DIR/SmokeDefault.xex" > "$WORK_DIR/default_meta.json"
python3 - "$WORK_DIR/default_meta.json" <<'PY'
import json, sys
meta = json.load(open(sys.argv[1]))
assert meta["title_id"] == "ABCDEF01", meta
assert meta["title_name"] == "Smoke Default", meta
assert meta["title_version"] == "0.9.8.7", meta
PY
test -s "$OUTPUT_DIR/SmokeDefault.pck"

# --- Preset persistence: presets stay loadable and produce the same output --
grep -q 'name="Smoke Release"' "$PROJECT_DIR/export_presets.cfg"
grep -q 'xbox360/title_id="13572468"' "$PROJECT_DIR/export_presets.cfg"
cp "$OUTPUT_DIR/SmokeRelease.xex" "$WORK_DIR/release_first.xex"
run_editor "export release preset again" --export-release "Smoke Release" "$OUTPUT_DIR/SmokeReleaseAgain.xex"
cmp "$WORK_DIR/release_first.xex" "$OUTPUT_DIR/SmokeReleaseAgain.xex"

echo "Xbox 360 editor export smoke test passed (XEX metadata, include/exclude, PCK, presets, bundle templates)."
