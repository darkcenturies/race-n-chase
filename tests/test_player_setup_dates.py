"""Player Setup shows file dates only for imported bitmaps."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest

from tests.engine import staged

SRC = Path(__file__).resolve().parents[1] / "src"


class PlayerSetupDateTests(unittest.TestCase):
    def test_only_dated_rows_draw_a_date(self):
        frontend = staged()["core/Frontend.cpp"]
        setup = frontend.split("CMenuManager::DrawPlayerSetupScreen()", 1)[1]
        scan = setup.split("FindFirstFile(", 1)[1].split("FindClose(handle)", 1)[0]
        self.assertIn("new tSkinInfo{}", scan)
        guarded = scan.split("if (Re3PlayerSetupShowFileDate(logical)) {", 1)[1].split("}", 1)[0]
        self.assertIn("GetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE", guarded)
        self.assertEqual(scan.count("GetDateFormat("), 1)
        draw = setup.split("if (m_pSelectedSkin->date[0]) {", 1)[1].split("}", 1)[0]
        self.assertIn("PLAYERSETUP_DATE_COLUMN_RIGHT", draw)

    @unittest.skipUnless(shutil.which("cl"), "Requires Visual C++")
    def test_catalogue_and_custom_skin_names(self):
        host = (SRC / "modloader/services/PlayerSetupHost.cpp").read_text(encoding="utf-8")
        begin = host.index("bool Re3PlayerSetupShowFileDate(")
        policy = host[begin:host.index("\n}", begin) + 2]
        fixture = '#include "SkinPresentation.h"\n#include <cassert>\n' + policy + r"""
int main() {
    for (const auto& skin : gta2k_skin::SkinPresentations())
        assert(!Re3PlayerSetupShowFileDate(skin.key));
    assert(!Re3PlayerSetupShowFileDate("PlAyA2"));
    assert(Re3PlayerSetupShowFileDate("playa2-custom"));
    assert(Re3PlayerSetupShowFileDate("My Jacket"));
}
"""
        include = SRC / "engine/shared"
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            (path / "test.cpp").write_text(fixture, encoding="ascii")
            subprocess.run(["cl", "/nologo", "/EHsc", "/std:c++17", f"/I{include}", f"/I{SRC / 'engine/integration'}", "test.cpp"],
                           cwd=path, check=True)
            subprocess.run([path / "test.exe"], cwd=path, check=True,
                           env=dict(os.environ, GTA_COLLECTION_TABLE_outfits=str(SRC.parent / "mods/open_beta/data/outfits.tsv")))
