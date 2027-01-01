import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tests.engine import staged


class MenuKeyTests(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows native text fallback")
    def test_control_action_captions_keep_their_case(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        root = Path(__file__).resolve().parents[1]
        with TemporaryDirectory() as temp:
            command = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /DINTEGRATED_BETA '
                       f'/I"{root / "src/engine/integration"}" /I"{root / "src/modloader/api"}" /I"{root / "src/modloader/services"}" '
                       f'"{root / "tests/ControlCaptions.cpp"}" "{root / "src/engine/TextHost.cpp"}"')
            subprocess.run(command, cwd=temp, shell=True, check=True, creationflags=flags)
            for linked in (False, True):
                args = [Path(temp) / "ControlCaptions.exe"] + (["linked"] if linked else [])
                env = dict(os.environ, GTA_COLLECTION_LINKED_PROFILE=str(int(linked)),
                           GTA_COLLECTION_TABLE_features=str(root / "mods/open_beta/data/features.tsv")))
                subprocess.run(args, cwd=temp, env=env, check=True, timeout=15, creationflags=flags)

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
