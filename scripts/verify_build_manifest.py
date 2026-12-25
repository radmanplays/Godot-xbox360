#!/usr/bin/env python3
"""Verify the integrity and source provenance of an Xbox 360 XEX manifest."""

import argparse

from write_build_manifest import verify_build_manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("xex", help="XEX file to verify")
    parser.add_argument(
        "--require-pinned",
        action="store_true",
        help="fail unless both source revisions match the pinned Godot/xsdk commits",
    )
    parser.add_argument("--manifest", help="sidecar manifest path (defaults to XEX + .manifest.json)")
    arguments = parser.parse_args()
    try:
        data = verify_build_manifest(
            arguments.xex, arguments.manifest, require_pinned=arguments.require_pinned
        )
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(
        "Verified %s (%s bytes, SHA-256 %s)"
        % (
            data["artifact"]["filename"],
            data["artifact"]["size_bytes"],
            data["artifact"]["sha256"],
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
