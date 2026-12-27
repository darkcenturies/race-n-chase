from pathlib import Path
import re
import tempfile
import unittest

from mods.open_beta import menu_keys


FONT = """#include "CollectionControllerArt.h"
void
CFont::Initialise(void)
{
\tLoadPCKeys("MODELS/PCBTNS.TXD");
}
void CFont::LoadPCKeys(const char* txdPath)
{
    txdPath = CollectionControllerArt::Resolve(txdPath);
}
#ifdef EX_PC_KEY_ICONS // Shutdown
    if (PCKeySlot != -1) CTxdStore::RemoveTxdSlot(PCKeySlot);
#endif
static float KeyAspect(CSprite2d* keys, int index) {
    auto* texture = keys[index].m_pTexture;
}
"""
START = "if (!reduxStartup.load()) { RsGlobal.quit = TRUE; break; }\nModLoader_InitialiseGame();\n"


class MenuKeyTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.font = self.root / "renderer/Font.cpp"
        self.win = self.root / "skel/win/win.cpp"
        self.font.parent.mkdir()
        self.win.parent.mkdir(parents=True)
        self.font.write_text(FONT)
        self.win.write_text(START * 2)

    def test_partial_dictionary_contains_every_menu_control(self):
        menu_keys.patch(self.root)
        font = self.font.read_text()
        keys = font.split("static bool MenuKey(", 1)[1].split("}", 1)[0]
        self.assertIn("key>=37 && key<=40", keys)
        self.assertIn("key=='L'", keys)
        self.assertEqual(set(re.findall(r"key==(\d+)", keys)), {"9", "13", "17", "27", "32"})
        self.assertIn("RwStreamSkip(stream,length)", font)
        self.assertIn("if (!LoadMenuKeys(", font)
        self.assertLess(font.index("if (!ready)"), font.index("CTxdStore::AddTxdSlot"))
        self.assertIn("if (dict) RwTexDictionaryDestroy(dict);", font)

    def test_live_reload_and_missing_key_promote_to_full_dictionary(self):
        menu_keys.patch(self.root)
        font = self.font.read_text()
        self.assertIn("!MenuKey(unsigned(index)+1)) Re3EnsureGameplayKeys();", font)
        reload = font.split("void CFont::LoadPCKeys(", 1)[1]
        self.assertLess(reload.index("startupKeysOnly=false;"), reload.index("CollectionControllerArt::Resolve"))
        self.assertIn("RemoveRefWithoutDelete(PCKeySlot)", reload)
        startup = self.win.read_text()
        self.assertEqual(startup.count("Re3EnsureGameplayKeys();\n                        ModLoader_InitialiseGame();"), 2)

    def test_missing_game_path_cannot_leave_one_source_patched(self):
        self.win.write_text(START)
        with self.assertRaisesRegex(ValueError, "load-save"):
            menu_keys.patch(self.root)
        self.assertEqual(self.font.read_text(), FONT)
