import unittest

from tests.engine import staged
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
        launcher = (ROOT / "mods/open_beta/Collection.cs").read_text(encoding="utf-8")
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
        files = staged()
        win = files["skel/win/win.cpp"]
        self.assertIn("Re3ControlIniPath()", win)
        self.assertIn("Re3LoadControlSettings()", win)
        self.assertIn('"ProductName", "Race\'n\'Chase"', files["skel/win/win.rc"])
        self.assertIn("Re3GameDataPath(worldFile.c_str()", files["core/FileMgr.cpp"])
        self.assertIn("filename=Re3GameDataPath(filename, true);", files["audio/oal/stream.cpp"])
        self.assertIn("if(def && def->texDict)", files["rw/TxdStore.cpp"])
        self.assertIn("if(gpWhiteTexture)", files["modelinfo/VehicleModelInfo.cpp"])
        self.assertIn("LoadAllRequestedModels(false)", files["core/Game.cpp"])
        clump = files["modelinfo/ClumpModelInfo.cpp"]
        self.assertIn("RpClumpClone(m_clump)", clump)
        self.assertIn("return nil;", clump)
        paths = (ROOT / "src/modloader/services/GameDataPath.cpp").read_text(encoding="utf-8")
        self.assertIn("RelativeFromRoot", paths)
        self.assertIn("GetCurrentDirectoryA", paths)
        self.assertIn("Refresh();", paths)
        self.assertIn('"txd"', paths)
        self.assertIn("Qualified(filename)", paths)
        self.assertIn("MODELS/PARTICLE.TXD", paths)
        self.assertIn("FILE_ATTRIBUTE_DIRECTORY", paths)
        self.assertIn("Re3Fcaseopen", paths)
        launcher = (ROOT / "mods/open_beta/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("bool components = edition.IsClean || stock || available.Any", launcher)
        self.assertIn("INVALID_HANDLE_VALUE", files["core/CdStream.cpp"])
        self.assertIn("enterAnim->hierarchy == nil", files["peds/PedAI.cpp"])
        self.assertIn('Re3Fopen(candidate,"rb")', files["audio/sampman_oal.cpp"])
        host = (ROOT / "src/engine/SettingsHost.cpp").read_text(encoding="utf-8")
        self.assertIn("ScrollMenuX(626)", host)
        self.assertIn("ScrollMenuX(628)", host)
        title = (ROOT / "src/modloader/services/CampaignGameplayHost.cpp").read_text(encoding="utf-8")
        self.assertIn("Race'n'Chase", title)
        self.assertNotIn("re3 Extended", title)
        launch = (ROOT / "mods/open_beta/FirstLaunch.cs").read_text(encoding="utf-8")
        self.assertIn('RaceControl.Write(Root, "Game", "DataPath", original)', launch)
        self.assertNotIn("re3betamod.ini", launch)

    def test_streaming_patch_requires_materialized_loader_and_real_call_site(self):
        source = staged()["modloader/src/plugins/gta3/std.stream/backend.cpp"]
        handler = source.split("CAbstractStreaming::GetCdStreamPath(const char* filepath_)", 1)[1].split("\n}", 1)[0]
        self.assertEqual(handler.count("return Re3ResolveCdPath(filepath_);"), 1)
        self.assertNotIn("return filepath_;", handler)
        self.assertIn("GTA_COLLECTION_ORIGINAL", source)

    def test_docs_name_the_global_control_file(self):
        guide = (ROOT / "docs/BUILDING.md").read_text(encoding="utf-8")
        self.assertIn("race-n-chase.ini", guide)
        self.assertNotIn("re3betamod.ini", guide)


if __name__ == "__main__":
    unittest.main()
