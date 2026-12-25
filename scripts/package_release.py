#!/usr/bin/env python3
"""Package the custom host editor and Xbox 360 templates without a .tpz file.

The bundle is a directory or ZIP with matching debug/release templates,
optional host editor, per-XEX manifests, SHA-256 checksums and a release
manifest JSON. It does not replace the pinned PowerPC build or validation.
"""

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from datetime import datetime, timezone
from pathlib import Path

TEMPLATE_DIR_NAME = "3.5.3.stable"


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def git_commit(root):
    try:
        return subprocess.check_output(
            ["git", "-C", str(root), "rev-parse", "HEAD"],
            universal_newlines=True, stderr=subprocess.DEVNULL,
        ).strip()
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def verify_sidecar_manifest(xex_path):
    manifest_path = Path(str(xex_path) + ".manifest.json")
    if not manifest_path.is_file():
        return None, "missing manifest: %s" % manifest_path
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from write_build_manifest import verify_build_manifest  # noqa: E402
    try:
        return verify_build_manifest(xex_path), None
    except ValueError as error:
        return None, str(error)


def package_release(out_dir, version, templates_dir=None, editor=None,
                    debug_xex=None, release_xex=None, project_root=None,
                    allow_unverified=False):
    root = Path(project_root) if project_root else Path(__file__).resolve().parents[1]
    out_dir = Path(out_dir)
    templates_dir = Path(templates_dir) if templates_dir else root / "godot-port"
    debug_path = Path(debug_xex) if debug_xex else templates_dir / "xbox360_debug.xex"
    release_path = Path(release_xex) if release_xex else templates_dir / "xbox360_release.xex"
    editor_path = Path(editor) if editor else None

    if not version or any(character in version for character in "/\\ "):
        raise ValueError("version must be a non-empty string without spaces or path separators")
    for label, path in (("debug template", debug_path), ("release template", release_path)):
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError("%s is missing or empty: %s" % (label, path))
    if editor_path is not None and (not editor_path.is_file() or editor_path.stat().st_size == 0):
        raise ValueError("editor binary is missing or empty: %s" % editor_path)

    bundle_name = "godot-xbox360-%s" % version
    staging = out_dir / bundle_name
    if staging.exists():
        shutil.rmtree(str(staging))
    (staging / "templates" / TEMPLATE_DIR_NAME).mkdir(parents=True)
    (staging / "manifests").mkdir()
    if editor_path is not None:
        (staging / "editor").mkdir()

    records = []
    verified_manifests = {}

    def copy_record(source, relative, kind):
        destination = staging / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(str(source), str(destination))
        records.append({
            "path": relative,
            "kind": kind,
            "size_bytes": destination.stat().st_size,
            "sha256": sha256_file(destination),
        })
        return destination

    copy_record(debug_path, "templates/%s/xbox360_debug.xex" % TEMPLATE_DIR_NAME, "debug_template")
    copy_record(release_path, "templates/%s/xbox360_release.xex" % TEMPLATE_DIR_NAME, "release_template")
    for label, source in (("debug", debug_path), ("release", release_path)):
        manifest, error = verify_sidecar_manifest(source)
        if error and not allow_unverified:
            raise ValueError("%s template manifest verification failed: %s" % (label, error))
        if manifest is not None:
            verified_manifests[label] = manifest
            copy_record(Path(str(source) + ".manifest.json"), "manifests/%s.manifest.json" % label, "manifest")
    if editor_path is not None:
        copy_record(editor_path, "editor/%s" % editor_path.name, "editor")

    release_manifest = {
        "schema_version": 1,
        "platform": "xbox360",
        "godot_version": "3.5.3",
        "port_version": version,
        "port_commit": git_commit(root),
        "generated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "template_directory": "templates/" + TEMPLATE_DIR_NAME,
        "template_directory_hint": "~/.local/share/godot/templates/" + TEMPLATE_DIR_NAME,
        "contains_editor": editor_path is not None,
        "files": sorted(records, key=lambda item: item["path"]),
    }
    manifest_path = staging / "release-manifest.json"
    manifest_path.write_text(json.dumps(release_manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")

    checksum_lines = []
    for item in release_manifest["files"]:
        checksum_lines.append("%s  %s\n" % (item["sha256"], item["path"]))
    checksum_lines.append("%s  release-manifest.json\n" % sha256_file(manifest_path))
    checksum_lines.sort()
    (staging / "SHA256SUMS").write_text("".join(checksum_lines), encoding="utf-8")

    archive_path = out_dir / (bundle_name + ".zip")
    if archive_path.exists():
        archive_path.unlink()
    with zipfile.ZipFile(str(archive_path), "w", zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(staging.rglob("*")):
            if path.is_file():
                archive.write(str(path), str(Path(bundle_name) / path.relative_to(staging)))
    return {
        "bundle_dir": str(staging),
        "archive": str(archive_path),
        "manifest": str(manifest_path),
        "checksums": str(staging / "SHA256SUMS"),
        "templates": sorted(verified_manifests.keys()),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out_dir")
    parser.add_argument("--version", default=None, help="release version (defaults to VERSION file)")
    parser.add_argument("--templates-dir", default=None)
    parser.add_argument("--debug-xex", default=None)
    parser.add_argument("--release-xex", default=None)
    parser.add_argument("--editor", default=None, help="custom host Godot editor binary")
    parser.add_argument("--allow-unverified", action="store_true",
                        help="allow templates without a valid sidecar manifest (not for releases)")
    arguments = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    version = arguments.version
    if version is None:
        version = (root / "VERSION").read_text(encoding="utf-8").strip() or "0.0.0"
    try:
        result = package_release(
            arguments.out_dir, version, arguments.templates_dir, arguments.editor,
            arguments.debug_xex, arguments.release_xex, root, arguments.allow_unverified,
        )
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print("Packaged release bundle: %s" % result["archive"])
    print("Directory: %s" % result["bundle_dir"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
