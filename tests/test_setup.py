import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from standalone.build import SOURCE, build
from tools.collection.build import verify_re3_release


class SetupTests(unittest.TestCase):
    def test_quarantined_input_is_rejected_before_staging(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "missing"
            with self.assertRaisesRegex(ValueError, "Release held"):
                build(path, path, path, path, path)
            with self.assertRaisesRegex(ValueError, "Release held"):
                verify_re3_release(path, "7C11B4F279AEBA6B7AA6D2ADE5625A04D90AC3BB6322F37087CF8008892D65CA")
            self.assertFalse(path.exists())

    def test_local_review_hold_precedes_engine_access(self):
        with tempfile.TemporaryDirectory() as temp, patch.dict(os.environ, {"LOCALAPPDATA": temp}):
            root = Path(temp) / "Race-n-Chase"
            root.mkdir()
            (root / "held-players.txt").write_text("AB" * 32 + "\n", encoding="utf-8-sig")
            with self.assertRaisesRegex(ValueError, "Release held"):
                verify_re3_release(root / "absent.exe", "ab" * 32)

    @unittest.skipUnless(os.name == "nt", "Windows sharing violations")
    def test_session_and_security_messages(self):
        compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        with tempfile.TemporaryDirectory() as temp:
            probe = Path(temp) / "Probe.cs"
            probe.write_text("""
using System;
using System.IO;
using System.ComponentModel;
using GtaCollection;
class Probe {
    static int Main() {
        using (SetupGuard.OpenSession(".")) {
            try { using (SetupGuard.OpenSession(".")) return 1; }
            catch (InvalidOperationException e) {
                if (!SetupGuard.Describe(e).Contains("already starting")) return 2;
            }
        }
        using (SetupGuard.OpenSession(".")) {}
        try { SetupGuard.CheckEngine("missing", "hash", File.ReadAllText); return 3; }
        catch (InvalidDataException e) {
            if (!SetupGuard.Describe(e).Contains("Protection history")) return 4;
        }
        foreach (int code in new[] {225, 226}) {
            if (!SetupGuard.Describe(new Win32Exception(code)).Contains("quarantined")) return 5;
            if (!SetupGuard.Describe(new IOException("test", unchecked((int)0x80070000) | code))
                           .Contains("quarantined")) return 6;
        }
        if (SetupGuard.Describe(new IOException("other")) != "other") return 7;
        return 0;
    }
}
""", encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", probe, SOURCE / "SetupGuard.cs"],
                           cwd=temp, check=True)
            subprocess.run([probe.with_suffix(".exe")], cwd=temp, check=True, timeout=15)
