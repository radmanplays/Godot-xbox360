"""Feature table evidence checks.

The compatibility table in FEATURES.md is the public claim about what works.
These checks stop a row from making a claim without a real source path or a
real test behind it: every backticked path must exist, every named test must
exist, and a row may only claim IMPLEMENTED when it names a test.
"""

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port" / "platform" / "xbox360"
TABLE = ROOT / "FEATURES.md"

STATUS_PREFIXES = (
    "NOT STARTED",
    "IN PROGRESS",
    "IMPLEMENTED",
    "VERIFIED",
    "BLOCKED",
    "PARTIAL",
    "NOT VERIFIED",
)

# A test name is valid if it appears in this text.
TEST_SOURCES = "\n".join(
    path.read_text(encoding="utf-8", errors="replace")
    for path in sorted((ROOT / "tests").glob("test_*"))
    if path.suffix in (".py", ".cpp")
)


def parse_rows():
    rows = []
    for line in TABLE.read_text(encoding="utf-8").splitlines():
        if not line.startswith("|"):
            continue
        cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
        if len(cells) < 4 or cells[0] in ("Subsystem", "---"):
            continue
        if set(cells[0]) <= set("-"):
            continue
        rows.append(cells)
    return rows


def resolve_path(token):
    token = token.strip()
    candidates = [
        ROOT / token,
        PORT / token,
        ROOT / "scripts" / token,
        ROOT / "tests" / token,
        ROOT / "docs" / token,
        ROOT / "bootstrap" / token,
    ]
    for candidate in candidates:
        if candidate.exists():
            return candidate
    return None


class FeatureEvidenceTest(unittest.TestCase):
    def test_feature_rows_use_a_known_status(self):
        for cells in parse_rows():
            status = cells[2]
            self.assertTrue(
                status.startswith(STATUS_PREFIXES),
                "%s has an unknown status: %s" % (cells[1], status),
            )

    def test_every_feature_row_names_an_existing_source_path(self):
        for cells in parse_rows():
            boundary = cells[3]
            # A token with a space is a command such as `setup.sh --check`.
            tokens = [
                token for token in re.findall(r"`([^`]+)`", boundary)
                if " " not in token and not token.endswith(":/") and
                ("/" in token or token.endswith((".py", ".cpp", ".h", ".sh", ".md")))
            ]
            with self.subTest(row=cells[1]):
                self.assertTrue(tokens, "names no source path in backticks")
                for token in tokens:
                    self.assertIsNotNone(resolve_path(token), "missing path: " + token)

    def test_named_tests_exist(self):
        for cells in parse_rows():
            # A test function name is never followed by a file extension.
            for name in set(re.findall(r"\b(test_[a-z0-9_]+)\b(?!\.)", cells[3])):
                self.assertIn(
                    "def %s(" % name,
                    TEST_SOURCES,
                    "%s names a missing test: %s" % (cells[1], name),
                )

    def test_implemented_rows_name_a_test(self):
        # An IMPLEMENTED row claims regression coverage, so it must point at one.
        for cells in parse_rows():
            if cells[2] != "IMPLEMENTED":
                continue
            with self.subTest(row=cells[1]):
                named = re.findall(r"\b(test_[a-z0-9_]+)\b(?!\.)", cells[3])
                self.assertTrue(
                    named,
                    "claims IMPLEMENTED without naming a test; name one or "
                    "downgrade the row to IMPLEMENTED IN SOURCE",
                )

    def test_blocked_rows_state_a_reason(self):
        for cells in parse_rows():
            if not cells[2].startswith(("BLOCKED", "NOT VERIFIED")):
                continue
            self.assertGreater(
                len(cells[3]), 40,
                "%s is blocked but states no reason" % cells[1],
            )


if __name__ == "__main__":
    unittest.main()
