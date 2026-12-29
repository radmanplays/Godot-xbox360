import importlib.util
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent


def load(name, relative_path):
    spec = importlib.util.spec_from_file_location(name, ROOT / relative_path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class BuildPatchTests(unittest.TestCase):
    def test_xbox360_templates_are_optimized(self):
        detect = load("xbox360_detect", "godot-port/platform/xbox360/detect.py")
        for target, optimize, expected in (("release", "speed", "-O3"), ("release_debug", "speed", "-O2"),
                                           ("release", "size", "-Os"), ("debug", "speed", "-g")):
            env = mock.MagicMock()
            values = {"target": target, "optimize": optimize, "ENV": {}}
            env.__getitem__.side_effect = lambda key: values.get(key, "")
            with mock.patch.object(detect, "can_build", return_value=True), \
                    mock.patch.object(detect, "_paths", return_value=("/xsdk", "/toolchain", "/toolchain/bin/p-")):
                detect.configure(env)
            env.Prepend.assert_any_call(CCFLAGS=[expected])

    def test_host_compiler_patches_apply_once(self):
        patcher = load("patch_godot", "scripts/patch_godot_xbox360.py")
        sources = {
            "thirdparty/libpng/pngpriv.h": "#  if defined(THINK_C) || defined(__SC__) || defined(TARGET_OS_MAC)\n",
            "thirdparty/zlib/zutil.h": "#if defined(MACOS) || defined(TARGET_OS_MAC)\n",
            "thirdparty/miniupnpc/src/connecthostport.c": "SO_RCVTIMEO, &timeout\nSO_SNDTIMEO, &timeout\n" * 2,
        }
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            for name, text in sources.items():
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_text(text, encoding="utf-8")
            patcher.patch_host_compilers(root)
            patcher.patch_host_compilers(root)
            patched = "".join((root / name).read_text(encoding="utf-8") for name in sources)
        self.assertNotIn("TARGET_OS_MAC", patched)
        self.assertEqual(patched.count("(const char *)&timeout"), 4)


if __name__ == "__main__":
    unittest.main()
