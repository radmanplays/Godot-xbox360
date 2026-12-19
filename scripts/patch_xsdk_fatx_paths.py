#!/usr/bin/env python3
"""Patch the pinned xsdk path resolver for FATX component and ANSI-path limits."""

import argparse
from pathlib import Path
import subprocess

PINNED_XSDK_COMMIT = "9e6de98f6b5d737bce0fecd2864edae94bdd2637"


def replace_once(text, old, new, marker):
    if marker in text:
        return text
    if old not in text:
        raise RuntimeError("Pinned xsdk path resolver changed; expected source fragment is missing")
    return text.replace(old, new, 1)


def patch_xsdk_paths(root):
    path_file = root / "src" / "path.c"
    if not path_file.is_file():
        raise RuntimeError("xsdk source file is missing: " + str(path_file))
    original = path_file.read_text(encoding="utf-8")
    text = original
    if "#include <errno.h>" not in text:
        raise RuntimeError("Pinned xsdk path resolver lacks errno definitions")

    helper = """/* FATX limits each component to 42 bytes. Godot passes UTF-8 strings
 * through ANSI_STRING, so reject non-ASCII bytes instead of mis-decoding them. */
enum { XBOX360_FATX_MAX_COMPONENT_BYTES = 42 };
static int xbox360_fatx_component_error(const char *component, size_t length)
{
    if (length > XBOX360_FATX_MAX_COMPONENT_BYTES)
        return ENAMETOOLONG;
    for (size_t i = 0; i < length; i++) {
        const unsigned char value = (unsigned char)component[i];
        if (value < 0x20 || value > 0x7E)
            return EILSEQ;
    }
    return 0;
}
static int xbox360_fatx_drive_prefix_error(const char *path, size_t length)
{
    if (length == 0)
        return EINVAL;
    return xbox360_fatx_component_error(path, length);
}

"""
    text = replace_once(
        text,
        "static int append_names(char resolved[XSDK_PATH_BYTES], const char *path)\n{",
        helper + "static int append_names(char resolved[XSDK_PATH_BYTES], const char *path)\n{",
        "xbox360_fatx_component_error",
    )
    drive_branch = """if (name_bytes > 0 && path[name_bytes - 1] == ':') {\n\t\t\tconst int drive_error = xbox360_fatx_drive_prefix_error(path, name_bytes - 1);\n\t\t\tif (drive_error) return drive_error;\n"""
    text = replace_once(
        text, drive_branch,
        """if (name_bytes > 0 && path[name_bytes - 1] == ':') {\n\t\t\tif (name_bytes == 1) return EINVAL;\n\t\t\tconst int drive_error = xbox360_fatx_component_error(path, name_bytes - 1);\n\t\t\tif (drive_error) return drive_error;\n""",
        "xbox360_fatx_drive_error",
    )

    old_branch = """\t\t} else if (name_bytes > 0 && !(name_bytes == 1 && path[0] == '.')) {
\t\t\tconst size_t separator_bytes = length > root ? 1 : 0;"""
    new_branch = """\t\t} else if (name_bytes > 0 && !(name_bytes == 1 && path[0] == '.')) {
\t\t\tconst int component_error = xbox360_fatx_component_error(path, name_bytes);
\t\t\tif (component_error) return component_error;
\t\t\tconst size_t separator_bytes = length > root ? 1 : 0;"""
    replace_once(
        text,
        "\tconst char *rest = start_path(path, base, resolved);",
        "\tconst char *first_end = path;\n"
        "\twhile (*first_end && !is_separator(*first_end)) ++first_end;\n"
        "\tconst char *colon = memchr(path, ':', (size_t)(first_end - path));\n"
        "\tif (colon) {\n"
        "\t\tconst int initial_drive_error = xbox360_fatx_drive_prefix_error(path, (size_t)(colon - path));\n"
        "\t\tif (initial_drive_error) return initial_drive_error;\n"
        "\t}\n"
        "\tconst char *rest = start_path(path, base, resolved);",
        "const int initial_drive_error",
    )

    text = replace_once(
        text, old_branch, new_branch,
        "if (component_error) return component_error;",
    )
    if text != original:
        path_file.write_text(text, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--allow-unpinned", action="store_true")
    args = parser.parse_args()
    root = args.root.resolve()
    if not args.allow_unpinned:
        result = subprocess.run(
            ["git", "-C", str(root), "rev-parse", "HEAD"],
            check=True, capture_output=True, text=True,
        )
        if result.stdout.strip() != PINNED_XSDK_COMMIT:
            raise SystemExit(
                "Expected pinned xsdk commit " + PINNED_XSDK_COMMIT +
                ", found " + result.stdout.strip()
            )
    patch_xsdk_paths(root)
    print("Applied FATX/ANSI path validation to " + str(root / "src" / "path.c"))


if __name__ == "__main__":
    main()
