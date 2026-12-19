#!/usr/bin/env bash
# CI cleanliness and pin checks. Run from the repository root.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

fail() { printf 'ci check failed: %s\n' "$*" >&2; exit 1; }
note() { printf '[ci] %s\n' "$*"; }

# 1. Source revision pins must be consistent across scripts, docs and workflows.
GODOT_PIN="6c814135b69d4e703956bacc2073b4b179ff5a00"
XSDK_PIN="9e6de98f6b5d737bce0fecd2864edae94bdd2637"
for file in \
  scripts/get_godot_source.sh scripts/install_godot_port.sh scripts/build_godot_port.sh \
  scripts/write_build_manifest.py scripts/setup.sh \
  .github/workflows/powerpc-build.yml .github/workflows/editor-export-validation.yml \
  README.md FEATURES.md docs/ENGINE_SERVICES_RENDERING_RESEARCH.md; do
  [[ -f "$file" ]] || fail "missing expected file: $file"
done
grep -q "$GODOT_PIN" README.md || fail "README.md is missing the pinned Godot commit"
grep -q "$GODOT_PIN" FEATURES.md || fail "FEATURES.md is missing the pinned Godot commit"
grep -q "$XSDK_PIN" FEATURES.md || fail "FEATURES.md is missing the pinned xsdk commit"
grep -q "$GODOT_PIN" scripts/install_godot_port.sh || fail "installer is missing the pinned Godot commit"
grep -q "$GODOT_PIN" scripts/build_godot_port.sh || fail "build script is missing the pinned Godot commit"
grep -q "$XSDK_PIN" .github/workflows/powerpc-build.yml || fail "PowerPC workflow is missing the pinned xsdk commit"
note "source revision pins are consistent"

# 2. Formatting: shell syntax, Python byte-compile and whitespace in owned code.
bash -n scripts/*.sh
python3 - <<'PY'
from pathlib import Path
import py_compile
import sys
root = Path(".")
errors = []
for path in sorted(root.glob("scripts/*.py")) + sorted(root.glob("tests/*.py")) + sorted((root / "godot-port/platform/xbox360").glob("*.py")):
    py_compile.compile(str(path), doraise=True)
for pattern in ("scripts/*.sh", "scripts/*.py", "tests/*.py", "docs/*.md", "README.md", "FEATURES.md", "CHANGELOG.md"):
    for path in sorted(root.glob(pattern)):
        text = path.read_text(encoding="utf-8")
        for number, line in enumerate(text.splitlines(), 1):
            if line.endswith(" ") or line.endswith("\t"):
                errors.append("%s:%d: trailing whitespace" % (path, number))
        if not text.endswith("\n"):
            errors.append("%s: missing final newline" % path)
if errors:
    print("\n".join(errors), file=sys.stderr)
    raise SystemExit(1)
PY
find . -type d -name __pycache__ -not -path "./.git/*" -exec rm -rf {} + 2>/dev/null || true
find . -type f -name "*.pyc" -not -path "./.git/*" -delete 2>/dev/null || true
note "formatting and Python syntax checks passed"

# 3. Host tests cover patch idempotence, clean installation and version pinning.
bash scripts/run_host_tests.sh
note "host regression suite passed"

# 4. Generated files must not remain in the working tree.
if command -v git >/dev/null 2>&1 && git rev-parse --is-inside-work-tree >/dev/null 2>&1; then
  if [[ -n "$(git status --porcelain --untracked-files=all | grep -E '__pycache__|\.pyc$|\.xex$|\.elf$|\.manifest\.json$|\.tmp$' || true)" ]]; then
    git status --short
    fail "generated artifacts are present in the working tree"
  fi
fi
note "no generated artifacts remain"
note "all CI checks passed"
