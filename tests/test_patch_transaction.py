#!/usr/bin/env python3
"""Regression tests for transactional Godot source patching."""
from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path
import contextlib
import io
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

    def test_missing_source_tree_is_rejected_without_changes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)

            with contextlib.redirect_stderr(io.StringIO()) as errors:
                result = PATCHER.apply_transaction(
                    root, PATCHER.REQUIRED_SOURCE_PATHS, PATCHER._patch_tree
                )

            self.assertEqual(result, 2)
            self.assertIn("Not a compatible Godot source tree", errors.getvalue())
            self.assertEqual(list(root.iterdir()), [])

    def test_second_run_publishes_nothing(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            first = root / "drivers/SCsub"
            first.parent.mkdir(parents=True)
            first.write_text("original\n", encoding="utf-8")

            def patch(staged_root):
                staged = staged_root / "drivers/SCsub"
                text = staged.read_text(encoding="utf-8")
                staged.write_text(text.replace("original", "patched"), encoding="utf-8")
                return 0

            paths = [Path("drivers/SCsub")]
            self.assertEqual(PATCHER.apply_transaction(root, paths, patch), 0)
            self.assertEqual(first.read_text(encoding="utf-8"), "patched\n")
            self.assertEqual(PATCHER.apply_transaction(root, paths, patch), 0)
            self.assertEqual(first.read_text(encoding="utf-8"), "patched\n")
            self.assertFalse(first.with_name(first.name + PATCHER.PATCH_TEMP_SUFFIX).exists())

    def test_nonzero_callback_result_publishes_nothing(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            original = root / "drivers/SCsub"
            original.parent.mkdir(parents=True)
            original.write_text("original\n", encoding="utf-8")

            def refuse(staged_root):
                (staged_root / "drivers/SCsub").write_text("patched\n", encoding="utf-8")
                return 2

            result = PATCHER.apply_transaction(root, [Path("drivers/SCsub")], refuse)

            self.assertEqual(result, 2)
            self.assertEqual(original.read_text(encoding="utf-8"), "original\n")
            self.assertFalse(original.with_name(original.name + PATCHER.PATCH_TEMP_SUFFIX).exists())


if __name__ == "__main__":
    unittest.main()
