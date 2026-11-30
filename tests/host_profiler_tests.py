"""Exercise the standalone profiler with the same command-line inputs as a real run."""

import json
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class HostProfilerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["xmake", "build", "osfsettings-performance"], cwd=ROOT, check=True)
        directory = tempfile.TemporaryDirectory(prefix="osf-profiler-fixtures-")
        cls.addClassCleanup(directory.cleanup)
        work = Path(directory.name)
        schema = work / "Settings" / "schemas" / "sample.json"
        schema.parent.mkdir(parents=True)
        cls.write_control(schema, "key", "F8")
        inventory = work / "inventory.json"
        inventory.write_text(json.dumps([{"FullName": str(schema)}]), encoding="utf-8")
        game = work / "keyboard-source.bin"
        game.write_bytes("Backspace\t0x08\t8\nTab\t0x09\t9\nF8\t0x77\t119\n\0".encode("utf-16-le"))
        cls.fixtures = work / "fixtures"
        subprocess.run([sys.executable, "-B", ROOT / "tools/performance-fixtures.py", cls.fixtures, inventory,
                        "--game-executable", game], check=True)

    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="osf-profiler-")
        self.addCleanup(directory.cleanup)
        self.work = Path(directory.name)
        self.output = self.work / "timings.json"
        self.fixture = self.work / "fixture"
        (self.fixture / "schemas").mkdir(parents=True)
        self.write_control(self.fixture / "schemas" / "settings.json", "bool", True)

    @staticmethod
    def write_control(path, kind, default):
        path.write_text(json.dumps({"groups": {"General": [{"key": "sample", "type": kind, "default": default}]}}),
                        encoding="utf-8")

    def profile(self, fixture, output, *args):
        return subprocess.run(["xmake", "run", "osfsettings-performance", fixture, output, *args],
                              cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=60)

    def test_installed_fixture_and_legacy_named_keyboard_defaults(self):
        installed = self.fixtures / "installed"
        result = self.profile(installed, self.output)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        report = json.loads(self.output.read_text(encoding="utf-8"))
        self.assertEqual((report["mods"], report["settings"]), (1, 1))

        table = self.work / "keyboard-table.utf16"
        (installed / table.name).rename(table)
        result = self.profile(installed, self.output, table)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        result = self.profile(installed, self.output)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("keyboard-table.utf16", result.stdout + result.stderr)

    def test_shared_page_group_framing(self):
        schemas = sorted((self.fixtures / "shared-page" / "schemas").glob("*.json"))
        self.assertEqual(len(schemas), 40)
        group_ids = set()
        host = schemas[0].stem
        for path in schemas:
            schema = json.loads(path.read_text(encoding="utf-8"))
            self.assertEqual(schema.get("extends"), None if path.stem == host else host)
            groups = schema["groups"]
            self.assertEqual(len(groups), 10)
            self.assertTrue(all(len(controls) == 25 for controls in groups.values()))
            group_ids.update(groups)
        self.assertEqual(len(group_ids), 400)

        # Profile the generated host and one extension to keep the functional check fast.
        fixture = self.work / "shared"
        (fixture / "schemas").mkdir(parents=True)
        for path in schemas[:2]:
            (fixture / "schemas" / path.name).write_bytes(path.read_bytes())
        result = self.profile(fixture, self.output)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        metric = json.loads(self.output.read_text(encoding="utf-8"))["page_groups"]
        self.assertEqual((metric["pages"], metric["headings"], metric["contributions"], metric["controls"]),
                         (1, 20, 20, 500))
        self.assertEqual(len(metric["samples_us"]), 41)

    def test_output_failures_preserve_previous_report(self):
        result = self.profile(self.fixture, self.work / "absent" / "timings.json")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Report directory does not exist", result.stdout + result.stderr)

        result = self.profile(self.fixture, self.output)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        previous = self.output.read_bytes()
        self.output.chmod(stat.S_IREAD)
        try:
            result = self.profile(self.fixture, self.output)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("cannot replace file", result.stdout + result.stderr)
            self.assertEqual(self.output.read_bytes(), previous)
        finally:
            self.output.chmod(stat.S_IREAD | stat.S_IWRITE)


if __name__ == "__main__":
    unittest.main()
