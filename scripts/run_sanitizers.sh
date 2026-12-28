#!/usr/bin/env bash
# Build and run every host C++ fixture under AddressSanitizer and UBSan.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="$(mktemp -d)"
trap 'rm -rf "$OUT_DIR"' EXIT
for source in "$ROOT_DIR"/tests/test_*.cpp; do
  name="$(basename "$source" .cpp)"
  echo "==> $name"
  "${CXX:-c++}" -std=c++11 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I "$ROOT_DIR/godot-port/platform/xbox360" "$source" -pthread -o "$OUT_DIR/$name"
  "$OUT_DIR/$name"
done
echo "All host C++ fixtures passed under ASan and UBSan."
