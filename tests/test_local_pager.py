"""Check the optional PC pager in memory without a game process or asset exports."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tests.engine import staged
from tools.open_beta.build import scan_defender

ROOT = Path(__file__).resolve().parents[1]
PROBE = r"""
#include "LocalPager.h"
#include <cassert>
#include <cstdio>

int main(int argc, char**)
{
    using namespace LocalPager;
    const std::uint16_t ok[]{'A',' ', 'a','9','.','!','~','?',0};
    const std::uint16_t longText[]{'1','2','3','4','5','6','7','8','9',0};
    const std::uint16_t extended[]{'H',0xe9,0};
    const std::uint16_t control[]{'X',10,0};
    assert(supported(ok) && supported(ok+8));
    assert(!supported(nullptr) && !supported(longText) && !supported(extended) && !supported(control));
    Sheet sheet;
    Bytes image, style(3803547), font(20748);
    assert(!sheet.load({}, image) && !sheet.load(std::filesystem::current_path(), image));
    assert(!sheet.decode(style, font, image));

    if (argc > 1) {
        assert(sheet.load(directory(), image));
        assert(image.size() == Side*Side*4 && !image[3]);
        auto visible = [&](Tile t) {
            unsigned count = 0;
            for (int y = t.y; y < t.y+t.h; ++y)
                for (int x = t.x; x < t.x+t.w; ++x)
                    if (image.at(4*(y*Side+x)+3)) ++count;
            return count;
        };
        assert(visible(Case) > 5000 && visible(Lamp) > 10);
        assert(visible(sheet.letter('A')) > 10 && visible(sheet.letter('0')) > 10);
        assert(sheet.letter('a').x == sheet.letter('A').x && sheet.letter('a').y == sheet.letter('A').y);
        assert(read(directory() / "style001.g24", style));
        assert(read(directory() / "pager2.fon", font));
        auto bad = style;
        bad[2651399 + 12*29 + 10] = 255;
        assert(!sheet.decode(bad, font, image));
        font[2] = 255;
        assert(!sheet.decode(style, font, image));
        puts("Validated local PC pager case, lamp and font.");
    }
}
"""


class LocalPagerTests(unittest.TestCase):
    def test_draw_and_fallback_stay_inside_the_existing_slide(self):
        tree = staged()
        hud = tree["renderer/Hud.cpp"]
        start = hud.index("if (!LocalPager::draw(")
        self.assertLess(hud.index("PlayFrontEndSound(SOUND_PAGER"), start)
        self.assertLess(start, hud.index("Sprites[HUD_PAGER].Draw("))
        self.assertLess(start, hud.index("CFont::SetFontStyle(FONT_PAGER);", start))
        self.assertIn("LocalPager::release();", hud)
        renderer = tree["renderer/LocalPager.inc"]
        for flag in ("BetaPager()", "BetaStory()", "IiiBeta()", 'Enabled("GTA_COLLECTION_CLASSIC")'):
            self.assertIn(flag, renderer)
        self.assertIn("!supported(text)", renderer)
        self.assertIn("CHud::m_PagerMessage[0] || PagerOn", tree["renderer/CollectionE3Logo.inc"])

    @unittest.skipUnless(os.name == "nt", "Windows x64 pager decoder")
    def test_native_decoder(self):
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
            folder = Path(work)
            (folder / "test.cpp").write_text(PROBE, encoding="utf-8")
            native = ROOT / "mods/open_beta/native"
            command = f'call "{setup}" >nul && cl /nologo /std:c++17 /EHsc /wd4996 /I"{native}" test.cpp'
            subprocess.run(command, cwd=folder, shell=True, check=True, creationflags=flags)
            scan_defender(folder / "test.exe")
            game = Path(os.environ.get("GTA1_DATA", "C:/Games/GTA Ready2Play/Game/gtadata"))
            local = (game / "style001.g24").is_file() and (game / "pager2.fon").is_file()
            subprocess.run([folder / "test.exe"] + (["local"] if local else []), cwd=folder, check=True,
                           timeout=15, creationflags=flags)
