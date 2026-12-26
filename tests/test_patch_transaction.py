#!/usr/bin/env python3
"""Regression tests for transactional Godot source patching."""
from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PATCHER_PATH = ROOT / "scripts/patch_godot_xbox360.py"
SPEC = spec_from_file_location("patch_godot_xbox360", PATCHER_PATH)
PATCHER = module_from_spec(SPEC)
SPEC.loader.exec_module(PATCHER)


class PatchTransactionTests(unittest.TestCase):
    def test_failed_patch_leaves_every_original_file_unchanged(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            first = root / "drivers/SCsub"
            second = root / "drivers/unix/os_unix.cpp"
            first.parent.mkdir(parents=True)
            second.parent.mkdir(parents=True)
            first.write_text("original first\n", encoding="utf-8")
            second.write_text("original second\n", encoding="utf-8")

            def fail_after_multiple_edits(staged_root):
                (staged_root / "drivers/SCsub").write_text("patched first\n", encoding="utf-8")
                (staged_root / "drivers/unix/os_unix.cpp").write_text(
                    "patched second\n", encoding="utf-8"
                )
                raise RuntimeError("simulated missing source anchor")

            with self.assertRaisesRegex(RuntimeError, "missing source anchor"):
                PATCHER.apply_transaction(
                    root,
                    [Path("drivers/SCsub"), Path("drivers/unix/os_unix.cpp")],
                    fail_after_multiple_edits,
                )

            self.assertEqual(first.read_text(encoding="utf-8"), "original first\n")
            self.assertEqual(second.read_text(encoding="utf-8"), "original second\n")
            self.assertFalse(first.with_name(first.name + ".xbox360-patch-tmp").exists())
            self.assertFalse(second.with_name(second.name + ".xbox360-patch-tmp").exists())

    def test_successful_patch_publishes_all_staged_files(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            first = root / "drivers/SCsub"
            second = root / "drivers/unix/os_unix.cpp"
            first.parent.mkdir(parents=True)
            second.parent.mkdir(parents=True)
            first.write_text("original first\n", encoding="utf-8")
            second.write_text("original second\n", encoding="utf-8")

            def patch(staged_root):
                (staged_root / "drivers/SCsub").write_text("patched first\n", encoding="utf-8")
                (staged_root / "drivers/unix/os_unix.cpp").write_text(
                    "patched second\n", encoding="utf-8"
                )
                return 0

            result = PATCHER.apply_transaction(
                root,
                [Path("drivers/SCsub"), Path("drivers/unix/os_unix.cpp")],
                patch,
            )

            self.assertEqual(result, 0)
            self.assertEqual(first.read_text(encoding="utf-8"), "patched first\n")
            self.assertEqual(second.read_text(encoding="utf-8"), "patched second\n")
            self.assertFalse(first.with_name(first.name + ".xbox360-patch-tmp").exists())
            self.assertFalse(second.with_name(second.name + ".xbox360-patch-tmp").exists())


if __name__ == "__main__":
    unittest.main()
