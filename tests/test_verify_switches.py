from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from mods.open_beta.verify_switches import verify_switches


class LiveSwitchTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.ini = self.root / "race-n-chase.ini"
        shipped = self.root / "engine/Beta-defaults.ini"
        shipped.parent.mkdir(parents=True)
        self.keys = [f"row{i}" for i in range(53)]
        self.members = dict(zip(self.keys, self.keys))
        self.members["additional"] = self.keys[-1]
        self.members.update({f"pack{i}": self.keys[-1] for i in range(75)})
        self.members.update({f"live{i}": self.keys[0] for i in range(3)})
        self.preset = ("[OpenBeta.Beta.IncludeMods]\r\n" + "\r\n".join(self.members) +
                       "\r\n[OpenBeta.Beta.KnownFolders]\r\nadditional\r\n").encode()
        shipped.write_bytes(self.preset.replace(b"[OpenBeta.", b"[Profiles."))
        self.ini.write_bytes(self.preset)
        self.calls = []
        self.fault = None

    def launch(self, mode, live):
        self.calls.append((mode, live))
        folder = self.root / ".test/.cache/Beta" / mode.title()
        folder.mkdir(parents=True, exist_ok=True)
        pid = len(self.calls)
        active = self.ini.read_text().split("[OpenBeta.Beta.KnownFolders]")[0].splitlines()[1:]
        self.assertIn("[OpenBeta.Beta.KnownFolders]\nadditional\n", self.ini.read_text())
        (folder / "collection-mod-catalog.txt").write_text("".join(
            f"mod\t{key}\t{int(key in active)}\tName\n" for key in self.keys))
        if self.fault == "partial" and mode == "demo":
            active.remove("additional")
        (folder / "verify-result.txt").write_text(
            f"pid={pid} distance=5.1 capture=1\nsettings_match=1\nhud=0\n"
            f"delivery={int(mode == 'demo')} missions={1 if mode == 'demo' else 80} reload=1\n"
            f"active=|{'|'.join(active)}|\n")
        self.assertTrue(live)
        (folder / "verify-owners.txt").write_text("".join(
            f"{key}\t{member}\n" for member, key in self.members.items()))
        rows = [f"{key} initial={int(key in active)} toggled=1 restored=1 PASS" for key in self.keys]
        if self.fault == "duplicate":
            rows[-1] = rows[-2]
        if self.fault == "pending":
            rows[-1] = f"{self.keys[-1]} saved=1 pending=1 restored=1 RESTART"
        if self.fault == "missing":
            rows.pop()
        if self.fault == "failed":
            rows[-1] = rows[-1].replace("restored=1", "restored=0")
        if self.fault == "new game":
            rows[-1] = rows[-1].replace(" PASS", " NEW_GAME PASS")
        end = "PASS pending_restart=16" if self.fault == "restart" else "PASS"
        (folder / "live-smoke.txt").write_text(f"pid={pid}\n" + "\n".join(rows) + f"\n{end}\n")
        return pid + int(self.fault == "wrong renderer")

    def check_live_profiles(self):
        report = verify_switches(self.root, self.launch)
        self.assertEqual(report["live"], len(self.keys))
        self.assertEqual(report["components_restored"], 132)
        self.assertEqual(self.calls, [("story", True), ("demo", True)])
        self.assertEqual(self.ini.read_bytes(), self.preset)

    @patch("mods.open_beta.verify_switches.time.time_ns", return_value=0)
    def test_live_switches(self, _):
        self.check_live_profiles()

    @patch("mods.open_beta.verify_switches.time.time_ns", return_value=0)
    def test_disabled_optional_switch(self, _):
        self.keys.append("vehicle-dynamics")
        self.members["vehicle-dynamics"] = "vehicle-dynamics"
        self.check_live_profiles()

    @patch("mods.open_beta.verify_switches.time.time_ns", return_value=0)
    def test_reject_incomplete_evidence_and_restore_preset(self, _):
        for self.fault, message in (("partial", "Wrong demo components"), ("duplicate", "repeated"),
                                    ("wrong renderer", "Wrong renderer"), ("pending", "Incomplete live"),
                                    ("restart", "in-process"), ("new game", "Incomplete live"),
                                    ("failed", "Incomplete live"), ("missing", "Missing switches")):
            with self.subTest(self.fault):
                self.calls.clear()
                with self.assertRaisesRegex(ValueError, message):
                    verify_switches(self.root, self.launch)
                self.assertEqual(self.ini.read_bytes(), self.preset)
