#!/usr/bin/env python3
"""Write a source-pinned manifest and SHA-256 digest beside a built Xbox 360 XEX."""

import argparse
import hashlib
import json
import os
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

PORT_DIR = Path(__file__).resolve().parents[1] / "godot-port" / "platform" / "xbox360"
sys.path.insert(0, str(PORT_DIR))
from title_metadata import validate_title_metadata  # noqa: E402

PINNED_GODOT_COMMIT = "6c814135b69d4e703956bacc2073b4b179ff5a00"
PINNED_XSDK_COMMIT = "9e6de98f6b5d737bce0fecd2864edae94bdd2637"


def get_git_revision(repository):
    """Return the checked-out source revision without depending on branch names."""
    return subprocess.check_output(
        ["git", "-C", str(repository), "rev-parse", "HEAD"],
        universal_newlines=True,
        stderr=subprocess.STDOUT,
    ).strip()


def sha256_file(path):
    digest = hashlib.sha256()
    with open(path, "rb") as artifact:
        for chunk in iter(lambda: artifact.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def build_manifest_data(xex_path, godot_revision, xsdk_revision, build_target,
                        title_id, title_name, title_version, generated_utc=None):
    """Build JSON-ready metadata from the actual source revisions and XEX bytes."""
    xex_path = Path(xex_path)
    if not xex_path.is_file():
        raise ValueError("XEX artifact does not exist: %s" % xex_path)
    artifact_size = xex_path.stat().st_size
    if artifact_size <= 0:
        raise ValueError("XEX artifact is empty: %s" % xex_path)
    if build_target not in ("debug", "release"):
        raise ValueError("build target must be debug or release")

    normalized_id, validated_name, validated_version = validate_title_metadata(
        title_id, title_name, title_version
    )
    if generated_utc is None:
        generated_utc = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    return {
        "schema_version": 1,
        "platform": "xbox360",
        "engine": {
            "version": "3.5.3",
            "commit": godot_revision,
            "matches_pinned_commit": godot_revision == PINNED_GODOT_COMMIT,
        },
        "sdk": {
            "name": "xsdk",
            "commit": xsdk_revision,
            "matches_pinned_commit": xsdk_revision == PINNED_XSDK_COMMIT,
        },
        "build": {
            "target": build_target,
            "architecture": "powerpc",
            "generated_utc": generated_utc,
        },
        "title": {
            "id": normalized_id,
            "name": validated_name,
            "version": validated_version,
        },
        "artifact": {
            "filename": xex_path.name,
            "size_bytes": artifact_size,
            "sha256": sha256_file(xex_path),
        },
    }


def write_build_manifest(xex_path, godot_source, xsdk_root, build_target,
                         title_id, title_name, title_version):
    data = build_manifest_data(
        xex_path,
        get_git_revision(godot_source),
        get_git_revision(xsdk_root),
        build_target,
        title_id,
        title_name,
        title_version,
    )
    manifest_path = Path(str(xex_path) + ".manifest.json")
    temporary_path = Path(str(manifest_path) + ".tmp")
    try:
        with temporary_path.open("w", encoding="utf-8", newline="\n") as manifest:
            json.dump(data, manifest, indent=2, sort_keys=True, ensure_ascii=False)
            manifest.write("\n")
        os.replace(str(temporary_path), str(manifest_path))
    finally:
        if temporary_path.exists():
            temporary_path.unlink()
    return manifest_path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("xex")
    parser.add_argument("godot_source")
    parser.add_argument("xsdk_root")
    parser.add_argument("build_target", choices=("debug", "release"))
    parser.add_argument("title_id")
    parser.add_argument("title_name")
    parser.add_argument("title_version")
    args = parser.parse_args()
    try:
        manifest = write_build_manifest(
            args.xex, args.godot_source, args.xsdk_root, args.build_target,
            args.title_id, args.title_name, args.title_version,
        )
    except (OSError, subprocess.CalledProcessError, ValueError) as error:
        parser.error(str(error))
    print("Wrote build manifest: %s" % manifest)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
