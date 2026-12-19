#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"
python3 tests/test_scaffold.py
python3 tests/test_port.py
python3 tests/test_export_workflow.py
python3 tests/test_xbox360_title_metadata.py
python3 tests/test_build_manifest.py
python3 tests/test_build_manifest.py
python3 -m py_compile scripts/write_build_manifest.py scripts/verify_build_manifest.py
bash -n scripts/*.sh
python3 -m py_compile godot-port/platform/xbox360/detect.py
rm -rf godot-port/platform/xbox360/__pycache__
echo "Host checks passed. This does not cross-build Godot or produce an XEX."
