from contextlib import redirect_stdout
import hashlib
from io import StringIO
import json
import os
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from mods.open_beta import verify_fulger as reference
from mods.open_beta.verify_startup import Window, reference_time
from tools.open_beta.verify import digest


class ReferenceTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.game = self.root / "isolated"
        self.game.mkdir()
        self.settings = patch.dict(os.environ, {"BETA_VERIFY_HEIGHT": "540"})
        self.settings.start()
        self.addCleanup(self.settings.stop)

    def test_matched_gate_uses_all_measured_samples(self):
        samples = [dict(run=i, warmup=i == 0, menu_before=0, menu_after=1,
                        start_qpc=77, interactive_qpc=77 + i + 1, qpc_hz=10_000_000,
                        first_interactive_ns=(i + 1) * 100) for i in range(11)]
        report = dict(samples=samples, renderer="D3D9", engine=reference.ENGINE,
                      librw=reference.LIBRW, fulger_ns=650)
        self.assertEqual(reference_time(report, "D3D9"), 650)
        with self.assertRaises(ValueError):
            reference_time(report, "D3D9 via DXVK")
        for changed in (dict(fulger_ns=651), dict(samples=samples[:-1]),
                        dict(samples=samples[:-1] + [dict(samples[-1], menu_after=0)]),
                        dict(samples=samples[:-1] + [dict(samples[-1], interactive_qpc=88 + 1)])):
            with self.assertRaises(ValueError):
                reference_time(dict(report, **changed), "D3D9")

    def test_pins_are_checked_before_writing(self):
        output = self.root / "overlay"
        with patch.object(reference.subprocess, "check_output",
                          side_effect=[reference.ENGINE.encode(), b"wrong renderer pin"]):
            with self.assertRaisesRegex(ValueError, "Unexpected pin"):
                reference.overlay(self.root, output)
        self.assertFalse(output.exists())

    def test_hidden_window_and_video_mode_agree(self):
        # Minimal source anchors, without importing an external player tree.
        code = """
return CreateWindow(AppClassName, WS_OVERLAPPEDWINDOW, (HWND)nil);
SystemParametersInfo(SPI_SETSCREENSAVEACTIVE, FALSE
ShowWindow(PSGLOBAL(window), cmdShow);
UpdateWindow(PSGLOBAL(window));
WinMain(
ShowCursor(TRUE);
SetErrorMode(0);
if (FrontEndMenuManager.m_nPrefsWindowed)
\t\tGcurSelVM = bestWndMode;
PSGLOBAL(fullScreen) = TRUE;
RECT rect;
// Have to get actual size
SystemParametersInfo(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, nil, SPIF_SENDCHANGE);
if ( _InputInitialise() == S_OK )
HRESULT _InputInitialiseMouse()
{
else if( IsForegroundApp() )
gGameState = CIntroMovie::FirstState();
CollectionVerifying() && getenv
startupReported = true;
FILE *f = fopen("verify-interactive.txt", "w");
if (!SelectGameDirectory())
"""
        for height in (540, 720, 1080, 1440):
            os.environ["BETA_VERIFY_HEIGHT"] = str(height)
            result = reference._windows(code)
            self.assertIn(f"vm.width={height*16//9};vm.height={height};", result)
            self.assertIn(f"WS_POPUP, -32000, -32000, {height*16//9}, {height},", result)
            self.assertIn("WS_EX_NOACTIVATE", result)
            self.assertNotIn("ShowWindow(", result)
            self.assertIn('getenv("FC_RESULT")', result)
            self.assertIn("ExitProcess(0)", result)
        os.environ["BETA_VERIFY_HEIGHT"] = "900"
        with self.assertRaises(ValueError):
            reference._windows(code)

    def test_verify_archive_and_report_missing_media(self):
        manifest = self.root / "beta-assets/manifest.json"
        manifest.parent.mkdir()
        member = {"name": "item.dff", "path": "archive-members/item.dff"}
        manifest.write_text(json.dumps({
            "files": [{"path": member["path"], "size": 3, "sha256": hashlib.sha256(b"one").hexdigest()},
                      {"path": "audio/absent.wav", "sha256": "unused"}],
            "archives": [{"path": "sample", "members": [member]}],
        }))
        directory = self.root / "sample.dir"
        directory.write_bytes(struct.pack("<II24s", 0, 1, b"item.dff"))
        image = self.root / "sample.img"
        image.write_bytes(b"one" + bytes(2045))
        files = {"beta-assets/manifest.json": digest(manifest)}
        with patch.object(reference, "MANIFEST", digest(manifest)):
            self.assertEqual(reference._assets(self.root, files), ["audio/absent.wav"])
            image.write_bytes(b"two" + bytes(2045))
            with self.assertRaisesRegex(ValueError, "Changed archive member"):
                reference._assets(self.root, files)
            directory.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "Incomplete index"):
                reference._assets(self.root, files)

    def test_reference_uses_shared_signal_and_excludes_only_warmup(self):
        player = self.root / "re3.exe"
        player.write_bytes(b"fixture")
        expected = digest(player)
        values = iter((5000, 95, 92, 1000, 71))
        seen = []

        def observe(root, args, env):
            self.assertEqual(args, [str(player)])
            self.assertEqual(env["RNC_VERIFY_INTERACTIVE"], "1")
            self.assertEqual(env["ALSOFT_DRIVERS"], "null")
            pid = len(seen) + 10
            signal = Path(env["FC_RESULT"])
            seen.append(signal)
            signal.write_text(f"pid={pid} qpc={5000 + next(values)} frequency=10000000 before=0 after=1")
            return Window(pid, 900, 1, 5000, 20000, 10000000)

        with patch.object(reference, "_isolated", side_effect=observe), \
                patch.object(reference, "_settings"), \
                patch.object(reference, "_stage", return_value=({"re3.exe": expected}, ["audio/absent.wav"])), \
                redirect_stdout(StringIO()):
            result = reference.benchmark(self.root, self.game, expected, 4)
        self.assertEqual(result["fulger_ns"], 9350)
        self.assertEqual(result["omitted"], ["audio/absent.wav"])
        self.assertEqual([r["warmup"] for r in result["samples"]], [True, False, False, False, False])
        self.assertEqual(result["samples"][0]["first_interactive_ns"], 500000)
        self.assertFalse(seen[0].exists())

    def test_wrong_game_path_never_launches(self):
        (self.root / "re3betamod.ini").write_text("[Game]\nDataPath=other\n")
        with patch.object(reference, "_isolated") as launch:
            with self.assertRaisesRegex(ValueError, "isolated"):
                reference.benchmark(self.root, self.game, "0" * 64, 3)
            launch.assert_not_called()
