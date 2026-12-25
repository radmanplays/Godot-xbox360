#!/usr/bin/env bash
# One-command clean-checkout setup for the Godot Xbox 360 port.
# It checks prerequisites and versions, fetches/validates the pinned Godot
# source, installs the platform overlay and can start the PowerPC build.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GODOT_COMMIT="6c814135b69d4e703956bacc2073b4b179ff5a00"
XSDK_COMMIT="9e6de98f6b5d737bce0fecd2864edae94bdd2637"
GODOT_SOURCE="${GODOT_SOURCE:-$ROOT_DIR/third_party/godot-3.5.3}"
XSDK_ROOT="${XSDK_ROOT:-$HOME/xsdk}"
XSDK_TOOLCHAIN="${XSDK_TOOLCHAIN:-$HOME/xsdk-gcc}"
MODE="install"
DO_BUILD=0
SKIP_BOOTSTRAP=0

usage() {
  cat <<'EOF'
Usage: scripts/setup.sh [options]

Checks dependencies, fetches/validates Godot 3.5.3, installs the platform
overlay and optionally starts the PowerPC XEX build.

Options:
  --check             Only run prerequisite checks; change nothing.
  --build             Run scripts/build_godot_port.sh after install.
  --source-dir DIR    Use or clone the Godot source at DIR.
  --xex-name NAME     Template filename for --build (default godot_xbox360.xex).
  --target TARGET     debug or release for --build (default release).
  --skip-bootstrap    Do not build the standalone xsdk bootstrap in --build mode.
  --skip-install      Do not install the overlay (already installed).
  -h, --help          Show this help.

Environment:
  GODOT_SOURCE, XSDK_ROOT, XSDK_TOOLCHAIN, JOBS, XBOX360_TITLE_ID,
  XBOX360_TITLE_NAME, XBOX360_TITLE_VERSION.
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --check) MODE="check"; shift ;;
    --build) DO_BUILD=1; shift ;;
    --source-dir) [[ $# -ge 2 ]] || { echo "error: --source-dir needs a value" >&2; exit 2; }; GODOT_SOURCE="$2"; shift 2 ;;
    --xex-name) [[ $# -ge 2 ]] || { echo "error: --xex-name needs a value" >&2; exit 2; }; XBOX360_XEX_NAME="$2"; shift 2 ;;
    --target) [[ $# -ge 2 ]] || { echo "error: --target needs a value" >&2; exit 2; }; GODOT_BUILD_TARGET="$2"; shift 2 ;;
    --skip-bootstrap) WRITE_MANIFEST=0; shift ;;
    --skip-install) MODE="skip-install"; shift ;;
    -h|--help) usage; exit 0 ;;
    *) echo "error: unknown option: $1" >&2; usage >&2; exit 2 ;;
  esac
done

fail() { printf 'error: %s\n' "$*" >&2; exit 2; }
note() { printf '[setup] %s\n' "$*"; }

# --- Tool and version checks -------------------------------------------------
[[ -d "$ROOT_DIR/.git" || -f "$ROOT_DIR/README.md" ]] || fail "Run this script from the repository checkout."
command -v python3 >/dev/null 2>&1 || fail "python3 is required (3.8 or newer)."
PYTHON_VERSION="$(python3 -c 'import sys; print("%d.%d" % sys.version_info[:2])')"
python3 -c 'import sys; raise SystemExit(0 if sys.version_info >= (3, 8) else 1)' || \
  fail "python3 3.8 or newer is required; found $PYTHON_VERSION."
# --- Godot source checks -----------------------------------------------------
check_godot_source() {
  local source="$1"
  if [[ ! -f "$source/SConstruct" || ! -d "$source/platform" ]]; then
    fail "GODOT_SOURCE is not a Godot source tree: $source (set --source-dir or GODOT_SOURCE)."
  fi
  if git -C "$source" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    local actual
    actual="$(git -C "$source" rev-parse HEAD)"
    if [[ "$actual" != "$GODOT_COMMIT" && "${GODOT_ALLOW_UNPINNED:-0}" != "1" ]]; then
      fail "Godot source revision $actual does not match pinned $GODOT_COMMIT (set GODOT_ALLOW_UNPINNED=1 to override)."
    fi
  else
    local version_file="$source/version.py"
    if [[ ! -f "$version_file" ]] || \
        ! grep -Eq '^major[[:space:]]*=[[:space:]]*3$' "$version_file" || \
        ! grep -Eq '^minor[[:space:]]*=[[:space:]]*5$' "$version_file" || \
        ! grep -Eq '^patch[[:space:]]*=[[:space:]]*3$' "$version_file"; then
      [[ "${GODOT_ALLOW_UNPINNED:-0}" == "1" ]] || \
        fail "Godot source at $source is not version 3.5.3 (set GODOT_ALLOW_UNPINNED=1 to override)."
    fi
  fi
}

if [[ "$MODE" == "check" ]]; then
  command -v git >/dev/null 2>&1 || fail "git is required to fetch the pinned Godot source."
  if [[ ! -d "$GODOT_SOURCE" ]]; then
    note "Godot source would be cloned with scripts/get_godot_source.sh into $GODOT_SOURCE"
  else
    check_godot_source "$GODOT_SOURCE"
  fi
  if [[ ! -d "$XSDK_ROOT" ]]; then
    note "xsdk checkout not found at $XSDK_ROOT (required for the PowerPC build)."
  elif git -C "$XSDK_ROOT" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    xsdk_actual="$(git -C "$XSDK_ROOT" rev-parse HEAD)"
    if [[ "$xsdk_actual" != "$XSDK_COMMIT" && "${XSDK_ALLOW_UNPINNED:-0}" != "1" ]]; then
      echo "error: xsdk revision $xsdk_actual does not match pinned $XSDK_COMMIT (set XSDK_ALLOW_UNPINNED=1 to override)." >&2
      exit 2
    fi
  else
    note "xsdk checkout at $XSDK_ROOT is not a git tree; its revision cannot be checked."
  fi
  note "Prerequisite check complete. python3=$PYTHON_VERSION Godot=$GODOT_SOURCE xsdk=$XSDK_ROOT toolchain=$XSDK_TOOLCHAIN"
  if [[ "$DO_BUILD" == "1" ]]; then
    for tool in scons make; do
      command -v "$tool" >/dev/null 2>&1 || fail "$tool is required for --build (install SCons and make)."
    done
    for tool in gcc g++ ar ranlib; do
      [[ -x "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-$tool" ]] || \
        fail "xsdk toolchain is missing $XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-$tool (see xsdk docs/GETTING_STARTED.md)."
    done
    [[ -f "$XSDK_ROOT/build/libxsdk.a" ]] || fail "xsdk library not built: $XSDK_ROOT/build/libxsdk.a"
    [[ -f "$XSDK_ROOT/tools/elf2xex.py" ]] || fail "xsdk XEX packager missing: $XSDK_ROOT/tools/elf2xex.py"
  fi
  exit 0
fi

# --- Fetch and validate Godot source ----------------------------------------
if [[ ! -d "$GODOT_SOURCE" ]]; then
  command -v git >/dev/null 2>&1 || fail "git is required to clone Godot 3.5.3."
  note "Cloning pinned Godot 3.5.3 into $GODOT_SOURCE"
  bash "$ROOT_DIR/scripts/get_godot_source.sh" "$GODOT_SOURCE"
else
  check_godot_source "$GODOT_SOURCE"
fi

# --- Install the overlay -----------------------------------------------------
if [[ "$MODE" == "install" ]]; then
  if [[ -e "$GODOT_SOURCE/platform/xbox360" ]]; then
    fail "$GODOT_SOURCE/platform/xbox360 already exists; use --skip-install or a fresh source checkout."
  fi
  note "Installing the Xbox 360 platform overlay into $GODOT_SOURCE"
  GODOT_SOURCE="$GODOT_SOURCE" bash "$ROOT_DIR/scripts/install_godot_port.sh"
else
  [[ -f "$GODOT_SOURCE/platform/xbox360/detect.py" ]] || \
    fail "$GODOT_SOURCE/platform/xbox360 is not installed; run without --skip-install first."
fi

if [[ "$DO_BUILD" == "1" ]]; then
  [[ "$GODOT_BUILD_TARGET" == "debug" || "$GODOT_BUILD_TARGET" == "release" ]] || \
    fail "--target must be debug or release."
  [[ -n "${XBOX360_XEX_NAME:-}" ]] || XBOX360_XEX_NAME="godot_xbox360.xex"
  [[ -n "${XSDK_ROOT:-}" ]] || fail "Set XSDK_ROOT to the xsdk source and toolchain checkout."
  [[ -f "$XSDK_ROOT/build/libxsdk.a" ]] || \
    fail "xsdk library not built: $XSDK_ROOT/build/libxsdk.a (follow xsdk docs/GETTING_STARTED.md, then run make)."
  [[ -f "$XSDK_ROOT/tools/elf2xex.py" ]] || fail "xsdk XEX packager missing: $XSDK_ROOT/tools/elf2xex.py"
  command -v scons >/dev/null 2>&1 || fail "SCons is required for --build (install with: pip install scons)."
  command -v make >/dev/null 2>&1 || fail "make is required for --build."
  for tool in gcc g++ ar ranlib; do
    [[ -x "$XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-$tool" ]] || \
      fail "xsdk toolchain is missing $XSDK_TOOLCHAIN/bin/powerpc-xsdk-elf-$tool (see xsdk docs/GETTING_STARTED.md)."
  done
  if [[ "$WRITE_MANIFEST" == "1" ]]; then
    note "Building standalone xsdk bootstrap smoke test"
    XSDK_ROOT="$XSDK_ROOT" XSDK_TOOLCHAIN="$XSDK_TOOLCHAIN" bash "$ROOT_DIR/scripts/build_bootstrap.sh"
  fi
  note "Building $GODOT_BUILD_TARGET XEX template with the pinned toolchain"
  GODOT_SOURCE="$GODOT_SOURCE" XSDK_ROOT="$XSDK_ROOT" XSDK_TOOLCHAIN="$XSDK_TOOLCHAIN" \
    GODOT_BUILD_TARGET="$GODOT_BUILD_TARGET" XBOX360_XEX_NAME="$XBOX360_XEX_NAME" \
    bash "$ROOT_DIR/scripts/build_godot_port.sh"
fi

note "Setup complete. Godot source: $GODOT_SOURCE"
note "Next: bash scripts/setup.sh --build (or scripts/build_godot_port.sh)."
