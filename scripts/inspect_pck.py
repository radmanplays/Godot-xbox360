#!/usr/bin/env python3
"""Inspect and validate a Godot 3.5 PCK resource pack (sidecar or embedded)."""

import argparse
import json
import struct
import sys
from pathlib import Path

PACK_HEADER_MAGIC = b"GDPC"
PACK_FORMAT_VERSION = 1
HEADER_FIXED_BYTES = 4 * 5 + 16 * 4 + 4  # magic..patch, 16 reserved u32, file_count


class PckError(ValueError):
    pass


def _find_pack_start(data, embedded):
    if not embedded:
        if data[:4] != PACK_HEADER_MAGIC:
            raise PckError("PCK magic is missing (expected GDPC at offset 0)")
        return 0
    if len(data) < 12 or data[-4:] != PACK_HEADER_MAGIC:
        raise PckError("embedded PCK trailer magic is missing")
    pack_size = struct.unpack_from("<Q", data, len(data) - 12)[0]
    start = len(data) - pack_size - 12
    if start < 0 or data[start:start + 4] != PACK_HEADER_MAGIC:
        raise PckError("embedded PCK start offset or size is invalid")
    return start


def parse_pck(data, embedded=False):
    data = bytes(data)
    start = _find_pack_start(data, embedded)
    if len(data) - start < HEADER_FIXED_BYTES:
        raise PckError("PCK header is truncated")
    magic, version, major, minor, patch = struct.unpack_from("<5I", data, start)
    if magic != 0x43504447 or version != PACK_FORMAT_VERSION:
        raise PckError("unsupported PCK header or format version")
    file_count = struct.unpack_from("<I", data, start + 84)[0]
    cursor = start + 88
    entries = []
    for index in range(file_count):
        if len(data) - cursor < 4:
            raise PckError("PCK entry %d length is truncated" % index)
        path_length = struct.unpack_from("<I", data, cursor)[0]
        cursor += 4
        if len(data) - cursor < path_length + 8 + 8 + 16:
            raise PckError("PCK entry %d is truncated" % index)
        path = data[cursor:cursor + path_length].decode("utf-8", "replace")
        cursor += path_length
        offset, size = struct.unpack_from("<QQ", data, cursor)
        cursor += 16
        md5 = data[cursor:cursor + 16]
        cursor += 16
        entries.append({
            "path": path,
            "offset": offset,
            "size": size,
            "md5": md5.hex(),
        })
    return {
        "pack_start": start,
        "version": "%d.%d.%d" % (major, minor, patch),
        "format_version": version,
        "file_count": len(entries),
        "entries": entries,
    }


def verify_pck(data, embedded=False, require_md5=True):
    parsed = parse_pck(data, embedded)
    data = bytes(data)
    import hashlib
    for entry in parsed["entries"]:
        start = parsed["pack_start"] + entry["offset"]
        end = start + entry["size"]
        if start < parsed["pack_start"] or end > len(data):
            raise PckError("PCK entry is outside the file: %s" % entry["path"])
        if require_md5 and hashlib.md5(data[start:end]).hexdigest() != entry["md5"]:
            raise PckError("PCK entry MD5 mismatch: %s" % entry["path"])
    return parsed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pck")
    parser.add_argument("--embedded", action="store_true", help="read a PCK appended to an XEX/executable")
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--require", action="append", default=[], help="path substring that must exist")
    parser.add_argument("--forbid", action="append", default=[], help="path substring that must not exist")
    parser.add_argument("--no-md5", action="store_true")
    arguments = parser.parse_args()
    try:
        data = Path(arguments.pck).read_bytes()
        parsed = verify_pck(data, arguments.embedded, not arguments.no_md5)
    except (OSError, PckError) as error:
        parser.error(str(error))
    paths = [entry["path"] for entry in parsed["entries"]]
    if arguments.require:
        missing = [item for item in arguments.require if not any(item in path for path in paths)]
        if missing:
            parser.error("PCK is missing required paths: %s" % ", ".join(missing))
    if arguments.forbid:
        present = [item for item in arguments.forbid if any(item in path for path in paths)]
        if present:
            parser.error("PCK contains excluded paths: %s" % ", ".join(present))
    if arguments.json:
        print(json.dumps(parsed, indent=2, sort_keys=True))
    else:
        print("PCK %s: format %d, Godot %s, %d files" % (
            arguments.pck, parsed["format_version"], parsed["version"], parsed["file_count"]))
        for entry in parsed["entries"]:
            print("  %8d  %s" % (entry["size"], entry["path"]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
