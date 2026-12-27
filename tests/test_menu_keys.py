import re
import unittest

from tests.engine import staged


class MenuKeyTests(unittest.TestCase):
    def test_partial_dictionary_contains_every_menu_control(self):
        font = staged()["renderer/Font.cpp"]
        keys = font.split("static bool MenuKey(", 1)[1].split("}", 1)[0]
        self.assertIn("key>=37 && key<=40", keys)
        self.assertIn("key=='L'", keys)
        self.assertEqual(set(re.findall(r"key==(\d+)", keys)), {"9", "13", "17", "27", "32"})
        self.assertIn("RwStreamSkip(stream,length)", font)
        self.assertIn("if (!LoadMenuKeys(", font)
        self.assertLess(font.index("if (!ready)"), font.index("CTxdStore::AddTxdSlot"))
        self.assertIn("if (dict) RwTexDictionaryDestroy(dict);", font)

    def test_live_reload_and_missing_key_promote_to_full_dictionary(self):
        font = staged()["renderer/Font.cpp"]
        self.assertIn("!MenuKey(unsigned(index)+1)) Re3EnsureGameplayKeys();", font)
        reload = font.split("void CFont::LoadPCKeys(", 1)[1]
        self.assertLess(reload.index("startupKeysOnly=false;"), reload.index("CollectionControllerArt::Resolve"))
        self.assertIn("RemoveRefWithoutDelete(PCKeySlot)", reload)
        self.assertIn('if (startupKeysOnly) CFont::LoadPCKeys("MODELS/PCBTNS.TXD");', font)

    def test_both_gameplay_paths_finish_loading_keys_before_mods(self):
        win = staged()["skel/win/win.cpp"]
        frontend, new_game = win.split("case GS_INIT_PLAYING_GAME:")
        for path in (frontend.split("case GS_FRONTEND:")[1], new_game):
            self.assertRegex(path, r"\n\s*Re3EnsureGameplayKeys\(\);\s*ModLoader_InitialiseGame\(\);")
