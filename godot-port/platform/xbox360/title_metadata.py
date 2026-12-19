#!/usr/bin/env python3
"""Validate XEX title metadata accepted by the pinned xsdk elf2xex.py tool."""

import argparse
import re


_TITLE_ID = re.compile(r"[0-9a-fA-F]{8}\\Z")
_VERSION_WIDTHS = (4, 4, 16, 8)


def validate_title_metadata(title_id, title_name, title_version):
    """Return normalized metadata or raise ValueError with a build-facing reason."""
    if not isinstance(title_id, str) or not _TITLE_ID.fullmatch(title_id):
        raise ValueError("XBOX360_TITLE_ID must contain exactly eight hexadecimal digits")

    if not isinstance(title_name, str) or not title_name.strip():
        raise ValueError("XBOX360_TITLE_NAME must not be empty or whitespace")
    if any(ord(character) < 0x20 or ord(character) == 0x7F for character in title_name):
        raise ValueError("XBOX360_TITLE_NAME must not contain ASCII control characters")

    if not isinstance(title_version, str):
        raise ValueError("XBOX360_TITLE_VERSION must use major.minor.build.fix")
    parts = title_version.split(".")
    if len(parts) != len(_VERSION_WIDTHS) or any(
        not re.fullmatch(r"[0-9]+", part) for part in parts
    ):
        raise ValueError("XBOX360_TITLE_VERSION must use four non-negative decimal components")

    labels = ("major", "minor", "build", "fix")
    for label, part, bits in zip(labels, parts, _VERSION_WIDTHS):
        if int(part, 10) >= (1 << bits):
            raise ValueError(
                "XBOX360_TITLE_VERSION %s component must be less than %d"
                % (label, 1 << bits)
            )

    return title_id.upper(), title_name, title_version


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("title_id")
    parser.add_argument("title_name")
    parser.add_argument("title_version")
    arguments = parser.parse_args()
    try:
        validate_title_metadata(arguments.title_id, arguments.title_name, arguments.title_version)
    except ValueError as error:
        parser.error(str(error))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
