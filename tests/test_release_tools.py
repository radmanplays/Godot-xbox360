#!/usr/bin/env python3
"""Host tests for setup preflight, release packaging, checksums and PCK parsing."""
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from xex_metadata import build_xex  # noqa: E402
from write_build_manifest import write_build_manifest, PINNED_GODOT_COMMIT, PINNED_XSDK_COMMIT  # noqa: E402
from inspect_pck import parse_pck, verify_pck  # noqa: E402
import package_release  # noqa: E402


def make_fake_godot_tree(path):
    (path / "platform").mkdir(parents=True)
    (path / "SConstruct").write_text("# mock\n", encoding="utf-8")
    (path / "version.py").write_text("major = 3\nminor = 5\npatch = 3\n", encoding="utf-8")
    return path


def make_fake_xsdk_repo(path):
    subprocess.check_call(["git", "init", "-q", str(path)])
    subprocess.check_call(["git", "-C", str(path), "config", "user.email", "test@example.com"])
    subprocess.check_call(["git", "-C", str(path), "config", "user.name", "Test"])
    (path / "file.txt").write_text("xsdk\n", encoding="utf-8")
    subprocess.check_call(["git", "-C", str(path), "add", "."])
    subprocess.check_call(["git", "-C", str(path), "commit", "-q", "-m", "init"])
    return subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"], universal_newlines=True).strip()


def make_fake_godot_repo(path):
    subprocess.check_call(["git", "init", "-q", str(path)])
    subprocess.check_call(["git", "-C", str(path), "config", "user.email", "test@example.com"])
    subprocess.check_call(["git", "-C", str(path), "config", "user.name", "Test"])
    (path / "platform").mkdir()
    (path / "platform/linuxbsd").mkdir()
    (path / "SConstruct").write_text("# mock\n", encoding="utf-8")
    subprocess.check_call(["git", "-C", str(path), "add", "."])
    subprocess.check_call(["git", "-C", str(path), "commit", "-q", "-m", "init"])
    return path


class VersionSyncTests(unittest.TestCase):
    def test_version_file_matches_latest_changelog_release(self):
        version = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
        changelog = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
        headings = [line[3:].strip() for line in changelog.splitlines()
                    if line.startswith("## ")]
        self.assertTrue(version)
        self.assertRegex(version, r"^[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9.]+)?$")
        self.assertTrue(headings, "CHANGELOG.md has no release heading")
        self.assertEqual(headings[0].split()[0], version,
                         "VERSION must match the newest CHANGELOG release")


class SetupPreflightTests(unittest.TestCase):
    def run_setup(self, env, args=("--check",)):
        full_env = dict(os.environ)
        for key in ("GODOT_SOURCE", "XSDK_ROOT", "XSDK_TOOLCHAIN", "GODOT_ALLOW_UNPINNED", "XSDK_ALLOW_UNPINNED"):
            full_env.pop(key, None)
        full_env.update(env)
        return subprocess.run(["bash", str(ROOT / "scripts/setup.sh"), *args],
                              capture_output=True, text=True, env=full_env)

    def test_check_passes_with_pinned_godot_tree_and_warns_missing_xsdk(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            godot = make_fake_godot_tree(temp / "godot")
            result = self.run_setup({"GODOT_SOURCE": str(godot), "XSDK_ROOT": str(temp / "no-xsdk")})
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("xsdk checkout not found", result.stdout)
            self.assertIn("Prerequisite check complete", result.stdout)

    def test_check_rejects_unpinned_godot_git_revision(self):
        with tempfile.TemporaryDirectory() as temp:
            godot = make_fake_godot_repo(Path(temp) / "godot")
            result = self.run_setup({"GODOT_SOURCE": str(godot), "XSDK_ROOT": str(Path(temp) / "none")})
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("does not match pinned", result.stderr)

    def test_check_accepts_pinned_revisions_and_reports_missing_build_tools(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            godot = make_fake_godot_tree(temp / "godot")
            xsdk = Path(temp) / "xsdk"
            xsdk_commit = make_fake_xsdk_repo(xsdk)
            # Match the pinned xsdk by point the script's pin check at an override first.
            result = self.run_setup({"GODOT_SOURCE": str(godot), "XSDK_ROOT": str(xsdk),
                                     "XSDK_ALLOW_UNPINNED": "1"}, ("--check", "--build"))
            self.assertNotEqual(result.returncode, 0)
            # Which tool is reported first depends on whether the host already has SCons.
            self.assertRegex(result.stderr, "scons is required|xsdk toolchain is missing")

    def test_check_rejects_wrong_godot_version_without_git(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            godot = make_fake_godot_tree(temp / "godot")
            (godot / "version.py").write_text("major = 3\nminor = 2\npatch = 3\n", encoding="utf-8")
            result = self.run_setup({"GODOT_SOURCE": str(godot), "XSDK_ROOT": str(temp / "none")})
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("not version 3.5.3", result.stderr)


class PackageReleaseTests(unittest.TestCase):
    def make_template(self, temp, name, target):
        xex = temp / ("%s.xex" % name)
        xex.write_bytes(build_xex("474F4432", "Template", "0.1.0.0"))
        write_build_manifest(
            xex, temp / "godot", temp / "xsdk", target,
            "474F4432", "Template", "0.1.0.0",
        )
        return xex

    def write_fake_repos(self, temp):
        godot = temp / "godot"
        xsdk = temp / "xsdk"
        godot.mkdir()
        subprocess.check_call(["git", "init", "-q", str(godot)])
        subprocess.check_call(["git", "-C", str(godot), "config", "user.email", "t@example.com"])
        subprocess.check_call(["git", "-C", str(godot), "config", "user.name", "T"])
        (godot / "f").write_text("g\n", encoding="utf-8")
        subprocess.check_call(["git", "-C", str(godot), "add", "."])
        subprocess.check_call(["git", "-C", str(godot), "commit", "-q", "-m", "i"])
        subprocess.check_call(["git", "init", "-q", str(xsdk)])
        subprocess.check_call(["git", "-C", str(xsdk), "config", "user.email", "t@example.com"])
        subprocess.check_call(["git", "-C", str(xsdk), "config", "user.name", "T"])
        (xsdk / "f").write_text("x\n", encoding="utf-8")
        subprocess.check_call(["git", "-C", str(xsdk), "add", "."])
        subprocess.check_call(["git", "-C", str(xsdk), "commit", "-q", "-m", "i"])

    def test_package_writes_bundle_zip_checksums_and_manifest(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            self.write_fake_repos(temp)
            debug = self.make_template(temp, "debug", "debug")
            release = self.make_template(temp, "release", "release")
            editor = temp / "godot_editor"
            editor.write_bytes(b"#!/bin/sh\n")
            out = temp / "out"
            result = package_release.package_release(
                out, "1.2.3", editor=editor, debug_xex=debug, release_xex=release,
                project_root=temp,
            )
            staging = Path(result["bundle_dir"])
            self.assertTrue((staging / "templates/3.5.3.stable/xbox360_debug.xex").is_file())
            self.assertTrue((staging / "templates/3.5.3.stable/xbox360_release.xex").is_file())
            self.assertTrue((staging / "editor/godot_editor").is_file())
            manifest = json.loads((staging / "release-manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["port_version"], "1.2.3")
            self.assertTrue(manifest["contains_editor"])
            self.assertEqual({item["kind"] for item in manifest["files"]},
                             {"debug_template", "release_template", "manifest", "editor"})
            checksums = {}
            for line in (staging / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
                digest, relative = line.split("  ", 1)
                checksums[relative] = digest
            for item in manifest["files"]:
                self.assertEqual(checksums[item["path"]], item["sha256"])
                self.assertEqual(package_release.sha256_file(staging / item["path"]), item["sha256"])
            self.assertIn("release-manifest.json", checksums)
            with zipfile.ZipFile(result["archive"]) as archive:
                names = set(archive.namelist())
                self.assertIn("godot-xbox360-1.2.3/release-manifest.json", names)
                self.assertIn("godot-xbox360-1.2.3/SHA256SUMS", names)
                self.assertIn("godot-xbox360-1.2.3/templates/3.5.3.stable/xbox360_release.xex", names)

    def test_package_rejects_missing_or_tampered_templates(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            self.write_fake_repos(temp)
            debug = self.make_template(temp, "debug", "debug")
            release = self.make_template(temp, "release", "release")
            with self.assertRaises(ValueError):
                package_release.package_release(temp / "out", "1.0.0", debug_xex=debug,
                                                release_xex=temp / "missing.xex", project_root=temp)
            release.write_bytes(release.read_bytes() + b"tamper")
            with self.assertRaises(ValueError) as context:
                package_release.package_release(temp / "out", "1.0.0", debug_xex=debug,
                                                release_xex=release, project_root=temp)
            self.assertIn("SHA-256", str(context.exception))
            result = package_release.package_release(temp / "out2", "1.0.0", debug_xex=debug,
                                                     release_xex=release, project_root=temp,
                                                     allow_unverified=True)
            self.assertTrue(Path(result["archive"]).is_file())

    def test_install_editor_bundle_copies_templates_to_data_home(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            self.write_fake_repos(temp)
            debug = self.make_template(temp, "debug", "debug")
            release = self.make_template(temp, "release", "release")
            result = package_release.package_release(temp / "out", "2.0.0", debug_xex=debug,
                                                     release_xex=release, project_root=temp)
            data_home = temp / "data"
            env = dict(os.environ, XDG_DATA_HOME=str(data_home))
            subprocess.check_call(["bash", str(ROOT / "scripts/install_editor_bundle.sh"), result["bundle_dir"]],
                                  env=env)
            dest = data_home / "godot/templates/3.5.3.stable"
            self.assertTrue((dest / "xbox360_debug.xex").is_file())
            self.assertTrue((dest / "xbox360_release.xex").is_file())


class PckInspectorTests(unittest.TestCase):
    def build_pck(self, entries):
        header = b"GDPC" + struct.pack("<4I", 1, 3, 5, 3) + bytes(16 * 4)
        data_offset = 88 + sum(4 + len(path.encode("utf-8")) + 8 + 8 + 16 for path, _ in entries)
        table = struct.pack("<I", len(entries))
        payload = b""
        for path, content in entries:
            raw_path = path.encode("utf-8")
            digest = hashlib.md5(content).digest()
            table += struct.pack("<I", len(raw_path)) + raw_path
            table += struct.pack("<QQ", data_offset + len(payload), len(content)) + digest
            payload += content
        return header + table + payload

    def test_parse_and_verify_sidecar_pck_entries_and_md5(self):
        data = self.build_pck([("res://scripts/main.gd", b"print(1)"), ("res://keep.txt", b"keep")])
        parsed = verify_pck(data)
        self.assertEqual(parsed["file_count"], 2)
        self.assertEqual([entry["path"] for entry in parsed["entries"]],
                         ["res://scripts/main.gd", "res://keep.txt"])
        tampered = bytearray(data)
        tampered[-1] ^= 0xFF
        with self.assertRaises(ValueError):
            verify_pck(tampered)

    def test_cli_require_and_forbid_filters(self):
        with tempfile.TemporaryDirectory() as temp:
            pck = Path(temp) / "game.pck"
            pck.write_bytes(self.build_pck([("res://keep.txt", b"keep")]))
            base = [sys.executable, str(ROOT / "scripts/inspect_pck.py"), str(pck)]
            subprocess.check_call(base + ["--require", "keep.txt", "--forbid", "drop.txt", "--json"],
                                  stdout=subprocess.DEVNULL)
            self.assertNotEqual(subprocess.run(base + ["--forbid", "keep.txt"], capture_output=True).returncode, 0)
            self.assertNotEqual(subprocess.run(base + ["--require", "missing.txt"], capture_output=True).returncode, 0)

    def test_rejects_bad_magic_and_truncated_pack(self):
        with self.assertRaises(ValueError):
            parse_pck(b"NOTPCK" + bytes(200))
        with self.assertRaises(ValueError):
            parse_pck(b"GDPC" + bytes(10))


if __name__ == "__main__":
    unittest.main(verbosity=2)
