#!/usr/bin/env python3
"""Validate XEX title metadata accepted by the pinned xsdk elf2xex.py tool."""

import argparse
import re


_TITLE_ID = re.compile(r"[0-9a-fA-F]{8}")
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
    if not title_version:
        raise ValueError("XBOX360_TITLE_VERSION must use major.minor.build.fix")
    parts = title_version.split(".")
    if len(parts) != len(_VERSION_WIDTHS) or any(not part for part in parts):
        raise ValueError("XBOX360_TITLE_VERSION must use four non-negative decimal components")

    # Accumulate each component with the same bounded rule as
    # xex_metadata_patch.h. Never convert a whole component with int(), so an
    # arbitrarily long string cannot overflow or hit Python's digit limit.
    labels = ("major", "minor", "build", "fix")
    for label, part, bits in zip(labels, parts, _VERSION_WIDTHS):
        limit = 1 << bits
        value = 0
        for character in part:
            if character < "0" or character > "9":
                raise ValueError(
                    "XBOX360_TITLE_VERSION must use four non-negative decimal components"
                )
            value = value * 10 + (ord(character) - ord("0"))
            if value >= limit:
                raise ValueError(
                    "XBOX360_TITLE_VERSION %s component must be less than %d"
                    % (label, limit)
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
