#!/usr/bin/env python3
"""Tests for pinned Xbox 360 XEX artifact manifests."""
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from write_build_manifest import (  # noqa: E402
    PINNED_GODOT_COMMIT,
    PINNED_XSDK_COMMIT,
    build_manifest_data,
    verify_build_manifest,
)


class Xbox360BuildManifestTests(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.xex = Path(self.temp_dir.name) / "game.xex"
        self.payload = b"pinned-xex-artifact\x00fixture"
        self.xex.write_bytes(self.payload)

    def tearDown(self):
        self.temp_dir.cleanup()

    def test_manifest_contains_pins_title_and_artifact_digest(self):
        manifest = build_manifest_data(
            self.xex, PINNED_GODOT_COMMIT, PINNED_XSDK_COMMIT, "release",
            "474f4432", "Test Game", "1.2.300.4",
            generated_utc="2026-01-02T03:04:05Z",
        )
        self.assertEqual(manifest["engine"]["commit"], PINNED_GODOT_COMMIT)
        self.assertTrue(manifest["engine"]["matches_pinned_commit"])
        self.assertEqual(manifest["sdk"]["commit"], PINNED_XSDK_COMMIT)
        self.assertTrue(manifest["sdk"]["matches_pinned_commit"])
        self.assertEqual(manifest["title"]["id"], "474F4432")
        self.assertEqual(manifest["title"]["version"], "1.2.300.4")
        self.assertEqual(manifest["build"]["target"], "release")
        self.assertEqual(manifest["artifact"]["filename"], "game.xex")
        self.assertEqual(manifest["artifact"]["size_bytes"], len(self.payload))
        self.assertEqual(
            manifest["artifact"]["sha256"],
            hashlib.sha256(self.payload).hexdigest(),
        )

    def test_manifest_marks_explicit_unpinned_override(self):
        manifest = build_manifest_data(
            self.xex, "0" * 40, "1" * 40, "debug",
            "474F4432", "Test Game", "1.0.0.0",
        )
        self.assertFalse(manifest["engine"]["matches_pinned_commit"])
        self.assertFalse(manifest["sdk"]["matches_pinned_commit"])
        self.assertEqual(manifest["engine"]["commit"], "0" * 40)
        self.assertEqual(manifest["sdk"]["commit"], "1" * 40)

    def test_manifest_verification_accepts_original_and_rejects_tampering(self):
        manifest_data = build_manifest_data(
            self.xex, PINNED_GODOT_COMMIT, PINNED_XSDK_COMMIT, "release",
            "474F4432", "Test Game", "1.0.0.0",
            generated_utc="2026-01-02T03:04:05Z",
        )
        manifest_path = Path(str(self.xex) + ".manifest.json")
        manifest_path.write_text(json.dumps(manifest_data), encoding="utf-8")
        self.assertEqual(verify_build_manifest(self.xex, require_pinned=True), manifest_data)
        self.xex.write_bytes(self.payload + b"tampered")
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            verify_build_manifest(self.xex)

    def test_manifest_verifier_rejects_unpinned_sources_when_requested(self):
        manifest_data = build_manifest_data(
            self.xex, "0" * 40, "1" * 40, "debug",
            "474F4432", "Test Game", "1.0.0.0",
        )
        manifest_path = Path(str(self.xex) + ".manifest.json")
        manifest_path.write_text(json.dumps(manifest_data), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "pinned commit"):
            verify_build_manifest(self.xex, require_pinned=True)

    def test_manifest_rejects_missing_or_empty_xex_and_unknown_target(self):
        with self.assertRaisesRegex(ValueError, "does not exist"):
            build_manifest_data(
                self.xex.with_name("missing.xex"), PINNED_GODOT_COMMIT,
                PINNED_XSDK_COMMIT, "debug", "474F4432", "Test Game", "1.0.0.0",
            )
        self.xex.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "empty"):
            build_manifest_data(
                self.xex, PINNED_GODOT_COMMIT, PINNED_XSDK_COMMIT,
                "debug", "474F4432", "Test Game", "1.0.0.0",
            )
        self.xex.write_bytes(self.payload)
        with self.assertRaisesRegex(ValueError, "debug or release"):
            build_manifest_data(
                self.xex, PINNED_GODOT_COMMIT, PINNED_XSDK_COMMIT,
                "profile", "474F4432", "Test Game", "1.0.0.0",
            )


if __name__ == "__main__":
    unittest.main(verbosity=2)
