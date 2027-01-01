"""Opt-in script diagnostics must never suppress game instructions."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/story"))
import scriptlogging


class ScriptLoggingTests(unittest.TestCase):
    def setUp(self):
        self.body = """#ifdef USE_ADVANCED_SCRIPT_DEBUG_OUTPUT
LogAfterScriptInitializing();
LogBeforeScriptProcessing();
LogOnStartProcessing();
LogBeforeProcessingCommand(command);
Execute(command);
LogAfterProcessingCommand(command);
LogAfterScriptProcessing();
#elif defined USE_BASIC_SCRIPT_DEBUG_OUTPUT
if (m_bMissionFlag) DebugAddText(message);
#endif
"""

    def test_only_diagnostics_are_guarded(self):
        text = scriptlogging.adapt(self.body)
        self.assertIn('getenv("RNC_SCRIPT_LOG")', text)
        self.assertIn("setting[0] == '1' && setting[1] == 0", text)
        self.assertEqual(text.count("if (RncScriptLogging()) Log"), 6)
        self.assertIn("if (m_bMissionFlag && RncScriptLogging()) DebugAddText", text)
        self.assertIn("\nExecute(command);\n", text)
        self.assertEqual(scriptlogging.adapt(text), text)

    def test_changed_sources_are_rejected(self):
        for old in ("LogOnStartProcessing();", "DebugAddText"):
            with self.assertRaises(ValueError):
                scriptlogging.adapt(self.body.replace(old, ""))

    def test_source_encoding_and_absent_script(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            scriptlogging.patch("hosted", root)
            path = root / "src/control/Script.cpp"
            path.parent.mkdir(parents=True)
            path.write_bytes(b"// \xff\r\n" + self.body.replace("\n", "\r\n").encode())
            scriptlogging.patch("classic", root)
            self.assertIn(b"// \xff\r\n", path.read_bytes())
            self.assertNotIn(b"\n", path.read_bytes().replace(b"\r\n", b""))


if __name__ == "__main__":
    unittest.main()
