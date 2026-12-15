# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the local publication boundary without Git, GitHub or signing credentials."""
import json
from pathlib import Path
import tempfile
import unittest
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from prepare_release import prepare, release_plan, sha256


class ReleasePreparationTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.exe = self.root / "Lem.exe"
        self.exe.write_bytes(b"fixture")
        self.windows = dict(version="1.2.3-rc.2", auth="legacy", platform="windows-x86_64", verified=True, qt_network_version="6.12.1",
                            executable=str(self.exe), sha256=sha256(self.exe))

    def receipt(self, name, **values):
        path = self.root / name
        path.write_text(json.dumps(values), encoding="utf-8")
        return path

    def test_plan_and_materialise(self):
        receipt = self.receipt("windows.json", **self.windows)
        version, files = release_plan([receipt], None)
        self.assertEqual(version, "1.2.3-rc.2")
        name = "LEM-1.2.3-rc.2-windows-x86_64-legacy.exe"
        self.assertEqual(list(files), [name])
        target = self.root / "output"
        self.assertFalse(target.exists())
        prepare(files, target, None)
        self.assertEqual((target / name).read_bytes(), self.exe.read_bytes())
        self.assertIn(sha256(self.exe), (target / "SHA256SUMS.txt").read_text())
        with self.assertRaises(ValueError):
            prepare(files, target, None)

    def test_wrong_inputs_stop(self):
        receipt = self.receipt("windows.json", **self.windows)
        with self.assertRaises(ValueError):
            release_plan([receipt, receipt], None)
        self.exe.write_bytes(b"changed")
        with self.assertRaises(ValueError):
            release_plan([receipt], None)
        for key, value in (("auth", "other"), ("version", "1.2.3-rc.02"), ("verified", False)):
            with self.subTest(key=key):
                bad = dict(self.windows, sha256=sha256(self.exe))
                bad[key] = value
                with self.assertRaises(ValueError):
                    release_plan([self.receipt("bad.json", **bad)], None)

    def test_qt_network_version_required_even_with_a_valid_artifact_hash(self):
        for network in (None, "", "6.12", "6.12.0", "6.11.3", "6.12.1-beta"):
            with self.subTest(network=network):
                meta = dict(self.windows, qt_network_version=network)
                if network is None:
                    del meta["qt_network_version"]
                with self.assertRaisesRegex(ValueError, "Qt Network"):
                    release_plan([self.receipt("old.json", **meta)], None)
        later = dict(self.windows, qt_network_version="6.12.10")
        release_plan([self.receipt("later.json", **later)], None)

    def test_apk_code_and_signature(self):
        apk = dict(version=self.windows["version"], auth="entra", abi="arm64-v8a", android_code=30, qt_network_version="6.12.1",
                   apk=str(self.exe), sha256=sha256(self.exe), config={"type": "Release"})
        receipt = self.receipt("apk.json", **apk)
        with self.assertRaises(ValueError):
            release_plan([receipt], 30)
        _, files = release_plan([receipt], 29)
        self.assertIn("LEM-1.2.3-rc.2-android-arm64-v8a-entra.apk", files)
        with self.assertRaises(ValueError):
            prepare(files, self.root / "unsigned", None)
        self.assertFalse((self.root / "unsigned").exists())
