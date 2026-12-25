#!/usr/bin/env python3
"""Tests for XEX title metadata validation against the pinned xsdk packer."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "godot-port/platform/xbox360"))

from title_metadata import validate_title_metadata


class Xbox360TitleMetadataTests(unittest.TestCase):
    def test_valid_metadata_and_case_normalization(self):
        self.assertEqual(
            validate_title_metadata("474f4432", "My Game", "15.15.65535.255"),
            ("474F4432", "My Game", "15.15.65535.255"),
        )

    def test_invalid_title_ids_are_rejected(self):
        for value in ("474F443", "474F44322", "474G4432", "0x474F4432", ""):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "eight hexadecimal"):
                validate_title_metadata(value, "Game", "1.0.0.0")

    def test_title_name_must_be_nonempty_and_printable(self):
        for value in ("", "   ", "My\nGame", "Bad\x7fName"):
            with self.subTest(value=value), self.assertRaises(ValueError):
                validate_title_metadata("474F4432", value, "1.0.0.0")

    def test_version_requires_four_decimal_components(self):
        for value in ("1.0.0", "1.0.0.0.1", "one.0.0.0", "-1.0.0.0", "1.0.+2.0"):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "four non-negative"):
                validate_title_metadata("474F4432", "Game", value)

    def test_version_components_match_xsdk_bit_widths(self):
        for value in ("16.0.0.0", "0.16.0.0", "0.0.65536.0", "0.0.0.256"):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "component"):
                validate_title_metadata("474F4432", "Game", value)

    def test_valid_version_boundaries(self):
        for value in (
            "0.0.0.0", "15.15.65535.255", "1.2.3.4", "0001.0002.00003.000004",
            "9.9.9.9", "10.10.10000.100",
        ):
            with self.subTest(value=value):
                self.assertEqual(
                    validate_title_metadata("474F4432", "Game", value)[2], value
                )

    def test_version_rejects_empty_and_missing_or_extra_components(self):
        for value in (
            "", ".", "1", "1.0", "1.0.0", "1.0.0.0.0", "1.0.0.0.", ".1.0.0.0",
            "1..0.0", "1.0..0", "1.0.0.", "1.0.0.0.1",
        ):
            with self.subTest(value=value), self.assertRaises(ValueError):
                validate_title_metadata("474F4432", "Game", value)

    def test_version_rejects_each_component_overflow_and_huge_inputs(self):
        huge = "9" * 4096
        for value in (
            "16.0.0.0", "0.16.0.0", "0.0.65536.0", "0.0.0.256",
            "17.0.0.0", "999.0.0.0", "0.65536.0.0", "0.0.4294967296.0",
            "0.0.0.257", "65536.0.0.0", "0.0.99999999999999999999.0",
            "%s.0.0.0" % huge, "0.%s.0.0" % huge, "0.0.%s.0" % huge,
            "0.0.0.%s" % huge, "9999999999999999999999999999999999999999.0.0.0",
            "\uff11.0.0.0", "1.\u0662.0.0",
        ):
            with self.subTest(value=value[:40]), self.assertRaises(ValueError):
                validate_title_metadata("474F4432", "Game", value)


if __name__ == "__main__":
    unittest.main(verbosity=2)
