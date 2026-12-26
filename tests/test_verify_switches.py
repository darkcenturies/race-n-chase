from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from standalone.verify_switches import verify_restarts


class RestartTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.ini = self.root / "race-n-chase.ini"
        shipped = self.root / "modloader/.data/Beta-defaults.ini"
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
        if self.fault == "partial" and pid == 4:
            active.append("additional")
        (folder / "verify-result.txt").write_text(
            f"pid={pid} distance=5.1 capture=1\nsettings_match=1\nhud=0\n"
            f"delivery={int(mode == 'demo')} reload=1\nactive=|{'|'.join(active)}|\n")
        if live:
            (folder / "verify-owners.txt").write_text("".join(
                f"{key}\t{member}\n" for member, key in self.members.items()))
            rows = [f"{key} initial=1 toggled=1 restored=1 PASS" for key in self.keys[:37]]
            rows.extend(f"{key} saved=1 pending=1 restored=1 RESTART" for key in self.keys[37:])
            if self.fault == "duplicate":
                rows[-1] = rows[-2]
            (folder / "live-smoke.txt").write_text(
                f"pid={pid}\n" + "\n".join(rows) + "\nPASS pending_restart=16\n")
        return pid + int(self.fault == "wrong renderer")

    @patch("standalone.verify_switches.time.time_ns", return_value=0)
    def test_grouped_restart(self, _):
        report = verify_restarts(self.root, self.launch)
        self.assertEqual(report["components_changed"], 92)
        self.assertEqual(report["components_restored"], 132)
        self.assertEqual(self.calls, [(mode, live) for live in (True, False, False)
                                      for mode in ("story", "demo")])
        self.assertEqual(self.ini.read_bytes(), self.preset)

    @patch("standalone.verify_switches.time.time_ns", return_value=0)
    def test_reject_incomplete_evidence_and_restore_preset(self, _):
        for self.fault, message in (("partial", "Wrong demo components"), ("duplicate", "repeated"),
                                    ("wrong renderer", "Wrong renderer")):
            with self.subTest(self.fault):
                self.calls.clear()
                with self.assertRaisesRegex(ValueError, message):
                    verify_restarts(self.root, self.launch)
                self.assertEqual(self.ini.read_bytes(), self.preset)
