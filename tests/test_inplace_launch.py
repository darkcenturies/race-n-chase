import tempfile
import unittest

from tools.collection.inplace_launch import patch_modloader_cd_paths
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class InPlaceLaunchTests(unittest.TestCase):
    def test_global_control_ini_has_banner_features_and_cutscenes(self):
        text = (ROOT / "mods/open_beta/race-n-chase.ini").read_text(encoding="utf-8")
        self.assertIn("Race'n'Chase", text)
        self.assertIn("[Game]", text)
        self.assertIn("DataPath=", text)
        self.assertIn("[Features]", text)
        self.assertIn("HealthRegenerationUpToHalf=1", text)
        self.assertIn("EnableDistantLights=1", text)
        self.assertIn("[Cutscenes]", text)
        self.assertIn("Blur=1", text)
        self.assertIn("StopMotion=0", text)
        banner = r""";           __________         ______       __________   __________
;    ______/   ____   \       /      |     /    _____/  /    _____/    __    ____    ___  __
;   /_____/   /___/   /\    /    /|  |    /    /::::/  /    /___:/    / /   /    |  /  / / /
;     ___/    ___   _/:/  /    /__|  |   /    /----'  /    ____/     /_'   /     | /  / /_'
;    /__/    /::\   \-' /     ____   |  /    /       /    /::::/          /   /| |/  /:/
;      /    /::/ \   \ /    /:::::|  | /    /______ /    /______         /   /:|    /:/
;     /____/::/   \___\____/::/   |__|/___________//___________/        /___/::|___/:/
;     \::::\:/     \::\::::\:/    \::\\:::::::::::/\:::::::::::/        \:::\:/\:::\:/
;      '----'       '--'----'      '--'-----------' '-----------'        '---'  '---'
;                __________   ____    ___      ______      __________   ________________
;         ______/    _____/  /   /   /  /     /      |    /    _____/  /    ___________/
;        /_____/    /::::/  /   /___/  /    /    /|  |   /    /____:  /    /____::::::/
;          ___/    /----'  /    ___   /   /    /__|  |   \_____    \ /    _____/-----'
;         /__/    /       /   /::/  /  /     ____   |    \:::/    //    /::::/
;       ____/    /______ /   /::/  /  /    /:::::|  | ______/    //    /_______________
;      /___/___________//___/::/__/  /____/::/   |__|/__________//____________________/
;          \:::::::::::/\:::\:/\::\  \::::\:/    \::\\::::::::::/\::::::::::::::::::::/
;           '----------' '---' '--'  '----'      '--'----------' '--------------------'"""
        self.assertEqual(text.partition("\n;\n")[0], banner)

    def test_standalone_reads_originals_in_place(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("BetaSession.RecoverPlay(legacy, editionProfile);", launcher)
        self.assertIn('GTA_COLLECTION_CACHE', launcher)
        self.assertIn('GTA_COLLECTION_USERFILES', launcher)
        self.assertIn('delivery ? "demo" : "story"', launcher)
        self.assertIn("if (direct) BetaSession.Remember(scratch, profile);", launcher)
        self.assertIn("Classic reads the prepared cache and DataPath in place.", launcher)
        self.assertIn("File.Copy(configSource, stagedConfig, true);", launcher)
        self.assertIn("StageInPlaceLoader(scratch, enabled, availablePixel != null);", launcher)
        self.assertIn("ExcludeAllMods=true", launcher)
        self.assertIn("IgnoreAllMods=", launcher)
        self.assertIn('"txd"', launcher)
        prepare = (ROOT / "tools/collection/prepare_gta2000.py").read_text(encoding="utf-8")
        self.assertIn("patch_inplace_launch(engine_root)", prepare)
        patch = (ROOT / "tools/collection/inplace_launch.py").read_text(encoding="utf-8")
        self.assertIn("Re3ControlIniPath()", patch)
        self.assertIn("Re3GameDataPath", patch)
        self.assertIn("Re3LoadControlSettings", patch)
        self.assertIn("ProductName", patch)
        self.assertIn("Re3Fopen", patch)
        self.assertIn("filename=Re3GameDataPath(filename, true);", patch)
        self.assertIn("if(def && def->texDict)", patch)
        self.assertIn("if(gpWhiteTexture)", patch)
        self.assertIn("Re3Fcaseopen", patch)
        self.assertIn("LoadAllRequestedModels(false)", patch)
        self.assertIn("RpClumpClone(m_clump)", patch)
        self.assertIn("return nil;", patch)
        paths = (ROOT / "src/mod_api/GameDataPath.cpp").read_text(encoding="utf-8")
        self.assertIn("RelativeFromRoot", paths)
        self.assertIn("GetCurrentDirectoryA", paths)
        self.assertIn("Refresh();", paths)
        self.assertIn('"txd"', paths)
        self.assertIn("Qualified(filename)", paths)
        self.assertIn("MODELS/PARTICLE.TXD", paths)
        self.assertIn("FILE_ATTRIBUTE_DIRECTORY", paths)
        self.assertIn("Re3Fcaseopen", paths)
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("bool components = edition.IsClean || stock || available.Any", launcher)
        self.assertIn("INVALID_HANDLE_VALUE", patch)
        self.assertIn("Re3ResolveCdPath", patch)
        self.assertIn("enterAnim->hierarchy", patch)
        self.assertIn('Re3Fopen(candidate,"rb")', patch)
        host = (ROOT / "src/mod_api/SettingsHost.cpp").read_text(encoding="utf-8")
        self.assertIn("ScrollMenuX(626)", host)
        self.assertIn("ScrollMenuX(628)", host)
        title = (ROOT / "src/mod_api/CampaignGameplayHost.cpp").read_text(encoding="utf-8")
        self.assertIn("Race'n'Chase", title)
        self.assertNotIn("re3 Extended", title)
        launch = (ROOT / "mods/open_beta/FirstLaunch.cs").read_text(encoding="utf-8")
        self.assertIn('RaceControl.Write(Root, "Game", "DataPath", original)', launch)
        self.assertNotIn("re3betamod.ini", launch)

    def test_streaming_patch_requires_materialized_loader_and_real_call_site(self):
        with tempfile.TemporaryDirectory() as folder:
            loader = Path(folder)
            backend = loader / "src/plugins/gta3/std.stream/backend.cpp"
            with self.assertRaises(FileNotFoundError):
                patch_modloader_cd_paths(loader)
            backend.parent.mkdir(parents=True)
            signature = "const char* CAbstractStreaming::GetCdStreamPath(const char* filepath_)\n"
            backend.write_text(signature + "{ return filepath_; }")
            with self.assertRaises(ValueError):
                patch_modloader_cd_paths(loader)
            backend.write_text(signature + "{\n    if(filepath_){\n        return filepath_;\n    }\n\n"
                               "    // It's abstract, ignore name but actually have a valid openable name\n"
                               "    return modloader::szNullFile;\n}")
            patch_modloader_cd_paths(loader)
            patch_modloader_cd_paths(loader)
            source = backend.read_text()
            self.assertEqual(source.count("return Re3ResolveCdPath(filepath_);"), 1)
            self.assertIn("GTA_COLLECTION_ORIGINAL", source)

    def test_docs_name_the_global_control_file(self):
        guide = (ROOT / "docs/BUILDING.md").read_text(encoding="utf-8")
        self.assertIn("race-n-chase.ini", guide)
        self.assertNotIn("re3betamod.ini", guide)


if __name__ == "__main__":
    unittest.main()
