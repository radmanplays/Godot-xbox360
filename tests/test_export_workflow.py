#!/usr/bin/env python3
"""Integration test for the Godot PCK export and XEX/PCK packaging helper."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/export_and_package.sh"


class ExportWorkflowTests(unittest.TestCase):
    def test_mock_editor_exports_pck_then_packages_beside_runtime(self):
        with tempfile.TemporaryDirectory() as temporary:
            temp = Path(temporary)
            project = temp / "project"
            project.mkdir()
            (project / "project.godot").write_text("; mock Godot project\n", encoding="utf-8")
            runtime = temp / "runtime.xex"
            runtime.write_bytes(b"mock XEX")
            output = temp / "dist"
            mock_editor = temp / "mock-godot"
            mock_editor.write_text(
                "#!/usr/bin/env bash\n"
                "set -euo pipefail\n"
                "printf '%s\\n' \"$@\" > \"$MOCK_GODOT_ARGS\"\n"
                "last=\"${!#}\"\n"
                "printf 'mock PCK data' > \"$last\"\n",
                encoding="utf-8",
            )
            mock_editor.chmod(0o755)
            arguments_log = temp / "editor-args.txt"
            environment = {
                **os.environ,
                "GODOT_EDITOR": str(mock_editor),
                "GODOT_XEX": str(runtime),
                "MOCK_GODOT_ARGS": str(arguments_log),
            }

            subprocess.check_call(
                ["bash", str(SCRIPT), str(project), "Linux/X11", str(output)],
                env=environment,
            )

            self.assertEqual((output / "godot_xbox360.xex").read_bytes(), b"mock XEX")
            self.assertEqual((output / "godot_xbox360.pck").read_bytes(), b"mock PCK data")
            exported_args = arguments_log.read_text(encoding="utf-8").splitlines()
            self.assertEqual(
                exported_args[:5],
                ["--no-window", "--path", str(project), "--export-pack", "Linux/X11"],
            )
            self.assertTrue(exported_args[-1].endswith(".pck"))
            self.assertFalse(any(output.glob(".godot-pck-export.*")))

    def test_missing_export_preset_arguments_fail_with_usage(self):
        result = subprocess.run(
            ["bash", str(SCRIPT)],
            env=os.environ.copy(),
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("Usage:", result.stderr)

    def test_scripts_use_only_godot_3_export_flags(self):
        # 3.5 ignores unknown flags and runs the game instead, so the editor never exits.
        for script in SCRIPT.parent.glob("*.sh"):
            self.assertNotIn("--export-release", script.read_text(encoding="utf-8"), script.name)


if __name__ == "__main__":
    unittest.main(verbosity=2)
