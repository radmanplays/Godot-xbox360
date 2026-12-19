#!/usr/bin/env bash
set -euo pipefail

GODOT_EDITOR="${GODOT_EDITOR:-}"
if [[ -z "$GODOT_EDITOR" || ! -x "$GODOT_EDITOR" ]]; then
  echo "Set GODOT_EDITOR to the executable custom host editor build." >&2
  exit 2
fi
if ! command -v xvfb-run >/dev/null 2>&1; then
  echo "xvfb-run is required to run the X11 editor in CI." >&2
  exit 2
fi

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
mkdir -p "$OUTPUT_DIR"

cat > "$PROJECT_DIR/project.godot" <<'EOF'
; Minimal project used to exercise the native Xbox 360 editor exporter.
config_version=4

[application]
config/name="Xbox 360 Export Smoke Test"
EOF

printf 'XBOX360-DEBUG-TEMPLATE-SMOKE\n' > "$WORK_DIR/xbox360_debug.xex"
printf 'XBOX360-RELEASE-TEMPLATE-SMOKE\n' > "$WORK_DIR/xbox360_release.xex"

cat > "$PROJECT_DIR/export_presets.cfg" <<EOF
[preset.0]

name="Xbox 360"
platform="Xbox 360"
runnable=false
custom_features=""
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path="build/SmokeRelease.xex"
script_export_mode=1
script_encryption_key=""

[preset.0.options]

custom_template/debug="$WORK_DIR/xbox360_debug.xex"
custom_template/release="$WORK_DIR/xbox360_release.xex"
binary_format/64_bits=false
binary_format/embed_pck=false
texture_format/s3tc=false
texture_format/etc=false
texture_format/etc2=false
EOF

xvfb-run -a "$GODOT_EDITOR" --path "$PROJECT_DIR" --export-release "Xbox 360" "$OUTPUT_DIR/SmokeRelease.xex"
cmp "$WORK_DIR/xbox360_release.xex" "$OUTPUT_DIR/SmokeRelease.xex"
test -s "$OUTPUT_DIR/SmokeRelease.pck"

xvfb-run -a "$GODOT_EDITOR" --path "$PROJECT_DIR" --export-debug "Xbox 360" "$OUTPUT_DIR/SmokeDebug.xex"
cmp "$WORK_DIR/xbox360_debug.xex" "$OUTPUT_DIR/SmokeDebug.xex"
test -s "$OUTPUT_DIR/SmokeDebug.pck"

echo "Xbox 360 editor export smoke test passed (mock XEX templates; PCKs generated)."
