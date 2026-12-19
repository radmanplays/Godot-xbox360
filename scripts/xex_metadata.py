#!/usr/bin/env python3
"""Build synthetic XEX2 metadata fixtures and inspect/patch XEX title metadata.

The fixture builder mirrors the layout used by the pinned xsdk elf2xex.py so
host tests can verify per-preset metadata repackaging without the xsdk tools.
"""

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

IMAGE_BASE = 0x82000000
PAGE_BYTES = 0x10000
SECURITY_INFO_BYTES = 0x184
HEADER_EXECUTION_INFO = 0x00040006
HEADER_RESOURCE_INFO = 0x000002FF
HEADER_FILE_FORMAT_INFO = 0x000003FF
HEADER_ENTRY_POINT = 0x00010100
HEADER_IMAGE_BASE_ADDRESS = 0x00010201

_TITLE_ID = __import__("re").compile(r"[0-9a-fA-F]{8}")
_VERSION_WIDTHS = (4, 4, 16, 8)


def validate_title_metadata(title_id, title_name, title_version):
    if not isinstance(title_id, str) or not _TITLE_ID.fullmatch(title_id):
        raise ValueError("title ID must contain exactly eight hexadecimal digits")
    if not isinstance(title_name, str) or not title_name.strip():
        raise ValueError("title name must not be empty or whitespace")
    if any(ord(character) < 0x20 or ord(character) == 0x7F for character in title_name):
        raise ValueError("title name must not contain ASCII control characters")
    if not isinstance(title_version, str) or not title_version:
        raise ValueError("title version must use major.minor.build.fix")
    parts = title_version.split(".")
    if len(parts) != 4 or any(not part for part in parts):
        raise ValueError("title version must use four non-negative decimal components")
    # Same bounded, ASCII-only accumulation as title_metadata.py and
    # xex_metadata_patch.h; do not pass long components to int().
    for label, part, bits in zip(("major", "minor", "build", "fix"), parts, _VERSION_WIDTHS):
        limit = 1 << bits
        value = 0
        for character in part:
            if character < "0" or character > "9":
                raise ValueError("title version must use four non-negative decimal components")
            value = value * 10 + (ord(character) - ord("0"))
            if value >= limit:
                raise ValueError("title version %s component must be less than %d" % (label, limit))
    return title_id.upper(), title_name, title_version


def parse_version(text):
    _, _, text = validate_title_metadata("474F4432", "Validate", text)
    major, minor, build, fix = (int(part, 10) for part in text.split("."))
    return (major << 28) | (minor << 24) | (build << 8) | fix


def title_database(name):
    text = name.encode("utf-8")
    strings = struct.pack(">HH", 0x8000, len(text)) + text
    xstr = struct.pack(">4sIIH", b"XSTR", 1, 2 + len(strings), 1) + strings
    xstc = struct.pack(">4sIII", b"XSTC", 1, 4, 1)
    entries = struct.pack(">HQII", 1, 0x58535443, 0, len(xstc))
    entries += struct.pack(">HQII", 3, 1, len(xstc), len(xstr))
    content_bytes = len(xstc) + len(xstr)
    free = struct.pack(">II", content_bytes, 0xFFFFFFFF - content_bytes)
    return struct.pack(">4sIIIII", b"XDBF", 0x10000, 2, 2, 1, 1) + entries + free + xstc + xstr


def _align(value, alignment):
    return (value + alignment - 1) & ~(alignment - 1)


def _sha1(*parts):
    digest = hashlib.sha1()
    for part in parts:
        digest.update(part)
    return digest.digest()


def _compression_blocks(image):
    blocks = []
    zero_page = bytes(0x1000)
    for offset in range(0, len(image), 0x1000):
        if image[offset:offset + 0x1000] == zero_page and blocks:
            blocks[-1][1] += 0x1000
        elif blocks and not blocks[-1][1]:
            blocks[-1][0] += 0x1000
        else:
            blocks.append([0x1000, 0])
    blocks[-1][1] = 0
    return blocks


def _file_data(image, blocks):
    data = bytearray()
    offset = 0
    for data_bytes, zero_bytes in blocks:
        data += image[offset:offset + data_bytes]
        offset += data_bytes + zero_bytes
    return bytes(data)


def build_xex(title_id, title_name, title_version, pages=2, database_offset=0x400):
    title_id, title_name, title_version = validate_title_metadata(title_id, title_name, title_version)
    numeric_id = int(title_id, 16)
    numeric_version = parse_version(title_version)
    image = bytearray(pages * PAGE_BYTES)
    image[0:4] = b"MZ\x90\x00"
    for offset in range(0x40, 0x400):
        image[offset] = (offset * 37 + 11) & 0xFF
    database = title_database(title_name)
    if database_offset + len(database) > 0x800 or database_offset + len(database) > PAGE_BYTES:
        raise ValueError("title name does not fit in the synthetic fixture database area")
    image[database_offset:database_offset + len(database)] = database
    for page in range(1, pages):
        image[page * PAGE_BYTES:(page + 1) * PAGE_BYTES] = bytes(PAGE_BYTES)
    blocks = _compression_blocks(image)
    data_bytes = _file_data(image, blocks)

    inline = {
        HEADER_IMAGE_BASE_ADDRESS: IMAGE_BASE,
        HEADER_ENTRY_POINT: IMAGE_BASE + 0x1000,
    }
    block_values = {
        HEADER_EXECUTION_INFO: struct.pack(">IIIIBBBBI", 0, numeric_version, 0, numeric_id, 0, 0, 1, 1, 0),
        HEADER_RESOURCE_INFO: struct.pack(">I8sII", 20, title_id.encode("ascii"), IMAGE_BASE + database_offset, len(database)),
        HEADER_FILE_FORMAT_INFO: struct.pack(">IHH", 8 + 8 * len(blocks), 0, 1)
        + b"".join(struct.pack(">II", *block) for block in blocks),
    }

    header_count = len(inline) + len(block_values)
    security_offset = _align(0x18 + 8 * header_count, 8)
    security_bytes = SECURITY_INFO_BYTES + len(image) // PAGE_BYTES * 24
    data_offset = _align(security_offset + security_bytes, 8)
    placed = {}
    block_data = bytearray()
    for key in sorted(block_values):
        placed[key] = data_offset + len(block_data)
        value = block_values[key]
        block_data += value + bytes(_align(len(value), 8) - len(value))
    header_size = _align(data_offset + len(block_data), 0x1000)

    table = bytearray()
    for key, value in sorted(inline.items()):
        table += struct.pack(">II", key, value)
    for key in sorted(placed):
        table += struct.pack(">II", key, placed[key])

    header = bytearray(header_size)
    struct.pack_into(">4sIIIII", header, 0, b"XEX2", 1, header_size, 0, security_offset, header_count)
    header[0x18:0x18 + len(table)] = table
    security = bytearray(SECURITY_INFO_BYTES)
    struct.pack_into(">II", security, 0, security_bytes, len(image))
    struct.pack_into(">III20sI20s", security, 0x108, 0x174, 0, IMAGE_BASE, bytes(20), 0, bytes(20))
    struct.pack_into(">III", security, 0x178, 0xFFFFFFFF, 0xFFFFFFFF, len(image) // PAGE_BYTES)
    header[security_offset:security_offset + SECURITY_INFO_BYTES] = security
    header[data_offset:data_offset + len(block_data)] = block_data
    digest = bytes(20)
    descriptors = bytearray(len(image) // PAGE_BYTES * 24)
    for page in reversed(range(len(image) // PAGE_BYTES)):
        descriptor = struct.pack(">I20s", 0x13, digest)
        descriptors[page * 24:(page + 1) * 24] = descriptor
        digest = _sha1(image[page * PAGE_BYTES:(page + 1) * PAGE_BYTES], descriptor)
    header[security_offset + 0x184:security_offset + security_bytes] = descriptors
    struct.pack_into("20s", header, security_offset + 0x114, digest)
    header_digest = _sha1(header[security_offset + 0x17C:], header[:security_offset + 8])
    header[security_offset + 0x164:security_offset + 0x178] = header_digest
    return bytes(header) + data_bytes


def inspect_xex(data, verify=True):
    if len(data) < 0x1000 or data[:4] != b"XEX2":
        raise ValueError("not an unencrypted XEX2 file")
    header_size, security_offset, header_count = struct.unpack_from(">I4xII", data, 8)
    keys = {}
    for index in range(header_count):
        key, value = struct.unpack_from(">II", data, 0x18 + index * 8)
        keys[key] = value
    image_base = keys[HEADER_IMAGE_BASE_ADDRESS]
    execution_offset = keys[HEADER_EXECUTION_INFO] & 0x7FFFFFFF
    resource_offset = keys[HEADER_RESOURCE_INFO] & 0x7FFFFFFF
    format_offset = keys[HEADER_FILE_FORMAT_INFO] & 0x7FFFFFFF
    _, version, _, numeric_id = struct.unpack_from(">IIII", data, execution_offset)
    resource_size, id_text, database_address, database_length = struct.unpack_from(">I8sII", data, resource_offset)
    file_format_length, _, _ = struct.unpack_from(">IHH", data, format_offset)
    blocks = []
    for index in range((file_format_length - 8) // 8):
        blocks.append(struct.unpack_from(">II", data, format_offset + 8 + index * 8))
    image_size = struct.unpack_from(">I", data, security_offset + 4)[0]
    image_flags = struct.unpack_from(">I", data, security_offset + 0x10C)[0]
    page_size = 0x1000 if image_flags & 0x10000000 else 0x10000
    image = bytearray()
    data_offset = header_size
    for data_bytes, zero_bytes in blocks:
        image += data[data_offset:data_offset + data_bytes] + bytes(zero_bytes)
        data_offset += data_bytes
    if len(image) > image_size:
        raise ValueError("compression blocks exceed the image size")
    image += bytes(image_size - len(image))
    database_offset = database_address - image_base
    database = bytes(image[database_offset:database_offset + database_length])
    name_length = struct.unpack_from(">H", database, 100)[0]
    title_name = database[102:102 + name_length].decode("utf-8")
    version_text = "%d.%d.%d.%d" % ((version >> 28) & 0xF, (version >> 24) & 0xF,
                                    (version >> 8) & 0xFFFF, version & 0xFF)
    expected_digest = bytes(20)
    descriptors_offset = security_offset + SECURITY_INFO_BYTES
    for page in reversed(range(len(image) // page_size)):
        page_descriptor = bytes(data[descriptors_offset + page * 24:descriptors_offset + (page + 1) * 24])
        if page_descriptor[4:] != expected_digest:
            raise ValueError("page descriptor digest chain is inconsistent")
        expected_digest = _sha1(bytes(image[page * page_size:(page + 1) * page_size]), page_descriptor)
    image_digest = bytes(data[security_offset + 0x114:security_offset + 0x128])
    if verify and image_digest != expected_digest:
        raise ValueError("image digest does not match the page descriptor chain")
    header_digest = bytes(data[security_offset + 0x164:security_offset + 0x178])
    expected_header = _sha1(data[security_offset + 0x17C:header_size], data[:security_offset + 8])
    if verify and header_digest != expected_header:
        raise ValueError("header digest does not match the header contents")
    return {
        "title_id": id_text.decode("ascii"),
        "title_id_field": "%08X" % numeric_id,
        "title_name": title_name,
        "title_version": version_text,
        "database_length": database_length,
        "image_size": image_size,
        "pages": len(image) // page_size,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)
    build = subparsers.add_parser("build")
    build.add_argument("output")
    build.add_argument("--title-id", default="474F4432")
    build.add_argument("--title-name", default="Godot Xbox 360")
    build.add_argument("--title-version", default="0.1.0.0")
    build.add_argument("--pages", type=int, default=2)
    inspect = subparsers.add_parser("inspect")
    inspect.add_argument("xex")
    inspect.add_argument("--no-verify", action="store_true")
    arguments = parser.parse_args()
    if arguments.command == "build":
        try:
            data = build_xex(arguments.title_id, arguments.title_name, arguments.title_version, arguments.pages)
        except ValueError as error:
            parser.error(str(error))
        Path(arguments.output).write_bytes(data)
        return 0
    try:
        metadata = inspect_xex(Path(arguments.xex).read_bytes(), verify=not arguments.no_verify)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(json.dumps(metadata, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
