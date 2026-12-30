#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"
python3 tests/test_scaffold.py
python3 tests/test_port.py
python3 tests/test_patch_transaction.py
python3 tests/test_export_workflow.py
python3 tests/test_xbox360_title_metadata.py
python3 tests/test_build_manifest.py
python3 tests/test_xex_metadata_patch.py
python3 tests/test_release_tools.py
python3 tests/test_os_helpers.py
python3 tests/test_rendering_features.py
python3 tests/test_xenos_backend.py
python3 tests/test_vulkan4xenon_adapter.py
c++ -std=c++11 -Wall -Wextra -Werror -I godot-port/platform/xbox360 tests/test_xenos_index_stream.cpp -o /tmp/test_xenos_index_stream
/tmp/test_xenos_index_stream
rm -f /tmp/test_xenos_index_stream
c++ -std=c++11 -Wall -Wextra -Werror -I godot-port/platform/xbox360 tests/test_xbox360_gpu_resource_registry.cpp -o /tmp/test_xbox360_gpu_resource_registry
/tmp/test_xbox360_gpu_resource_registry
rm -f /tmp/test_xbox360_gpu_resource_registry
c++ -std=c++11 -Wall -Wextra -Werror -I godot-port/platform/xbox360 tests/test_xbox360_gpu_frame_preflight.cpp -o /tmp/test_xbox360_gpu_frame_preflight
/tmp/test_xbox360_gpu_frame_preflight
rm -f /tmp/test_xbox360_gpu_frame_preflight
python3 tests/test_benchmarks.py
bash -n scripts/*.sh
python3 -m py_compile godot-port/platform/xbox360/detect.py
rm -rf godot-port/platform/xbox360/__pycache__
echo "Host checks passed. This does not cross-build Godot or produce an XEX."
