"""Exercise the cash provider without a game, renderer or font dictionary."""
import ctypes
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tools.collection.beta_counters import cash_digits
from tools.collection.build import scan_defender

ROOT = Path(__file__).resolve().parents[1]


class BasicMoneyFontTest(unittest.TestCase):
    def test_only_cash_is_redirected_and_both_stock_passes_survive(self):
        prefix = 'sprintf(sTemp, "$%08d", amount);\nAsciiToUnicode(sTemp, sPrint);\n'
        shadow = "CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(MONEY_X) + counterX, SCREEN_SCALE_Y(43.0f) + counterY, sPrint);"
        colour = "betaHudColours ? ModHudColour(0,255) : MONEY_COLOR"
        face = "CFont::PrintString(SCREEN_SCALE_FROM_RIGHT(MONEY_X), SCREEN_SCALE_Y(43.0f), sPrint);"
        suffix = "\nCFont::PrintString(x, y, menuLabel);\n"
        code = cash_digits(prefix + f"{shadow}\nCFont::SetColor({colour});\n{face}" + suffix)
        self.assertTrue(code.startswith(prefix) and code.endswith(suffix))
        self.assertIn(f"const CRGBA cashInk = {colour};", code)
        self.assertRegex(code, r"CollectionFeatures::BetaFonts\(\) &&\s+BetaHud::drawCash\(sPrint, cashInk, counterY\)")
        self.assertIn("if (!customCash) " + shadow, code)
        self.assertIn("if (!customCash) " + face, code)
        self.assertEqual(code.count("BetaHud::drawCash("), 1)

    @unittest.skipUnless(os.name == "nt", "Windows x64 native font provider")
    def test_cash_spans_preserve_formatting_colour_and_shadow(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        with TemporaryDirectory() as work:
            native = ROOT / "mods/open_beta/native"
            command = (f'call "{setup}" >nul && cl /nologo /std:c++17 /EHsc /MT /LD '
                       f'/I"{native}" /I"{ROOT}/src/modloader/api" /I"{ROOT}/tools/collection" /I"{ROOT}/src/core" '
                       f'/DRNC_PLUGIN_NAME=\\"BasicMoneyFont\\" "{native}/BasicMoneyFont.cpp" /Fe:BasicMoneyFont.asi')
            subprocess.run(command, cwd=work, shell=True, check=True, creationflags=flags)
            path = Path(work) / "BasicMoneyFont.asi"
            scan_defender(path)
            api = ctypes.CDLL(str(path))
            try:
                api.RncModuleV1.restype = ctypes.c_char_p
                self.assertEqual(api.RncModuleV1(), b"BasicMoneyFont")
                span = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_float, ctypes.c_float,
                                       ctypes.c_float, ctypes.c_float, ctypes.c_uint)
                api.Cash.argtypes = [ctypes.c_wchar_p, ctypes.c_uint, ctypes.c_float, ctypes.c_void_p, span]
                api.Cash.restype = None

                def draw(text, colour, depth=0):
                    spans = []
                    api.Cash(text, colour, depth, 7, span(lambda *row: spans.append(row)))
                    self.assertTrue(spans)
                    for context, l, t, r, b, ink in spans:
                        self.assertEqual(context, 7)
                        self.assertTrue(l < r and t < b)
                    return [row[1:] for row in spans]

                # The dollar sign has 21 runs, zero has 22 and the minus sign has one.
                zero = draw("$0", 0x55AA33)
                negative = draw("$-0", 0x55AA33)
                padded = draw("$00000000", 0x55AA33)
                self.assertEqual((len(zero), len(negative), len(padded)), (43, 44, 197))
                for face in (zero, negative, padded):
                    self.assertEqual({row[-1] for row in face}, {0x55AA33})
                    self.assertAlmostEqual(max(row[2] for row in face), 353, places=3)
                    self.assertAlmostEqual(face[-22][1], 91, places=3)
                self.assertLess(negative[0][0], zero[0][0])
                self.assertLess(padded[0][0], negative[0][0])

                # A nonzero drop submits one complete black pass before the flat face.
                coloured = draw("$-12345678", 0xCE4228)
                both = draw("$-12345678", 0xCE4228, 3.5)
                self.assertEqual(len(both), 2 * len(coloured))
                self.assertEqual(both[len(coloured):], coloured)
                for shadow, face in zip(both, coloured):
                    self.assertEqual((shadow[-1], face[-1]), (0, 0xCE4228))
                    for a, b in zip(shadow[:4], face[:4]):
                        self.assertAlmostEqual(a - b, 3.5, places=3)
            finally:
                import _ctypes
                _ctypes.FreeLibrary(api._handle)
