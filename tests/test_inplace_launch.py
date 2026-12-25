import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class InPlaceLaunchTests(unittest.TestCase):
    def test_global_control_ini_has_banner_features_and_cutscenes(self):
        text = (ROOT / "standalone/race-n-chase.ini").read_text(encoding="utf-8")
        self.assertIn("Race'n'Chase", text)
        self.assertIn("[Game]", text)
        self.assertIn("DataPath=", text)
        self.assertIn("[Features]", text)
        self.assertIn("HealthRegenerationUpToHalf=1", text)
        self.assertIn("EnableDistantLights=1", text)
        self.assertIn("[Cutscenes]", text)
        self.assertIn("Blur=1", text)
        self.assertIn("StopMotion=0", text)
        self.assertTrue(any(line.startswith(";") and "_" in line for line in text.splitlines()))

    def test_standalone_reads_originals_in_place(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("RecoverStandalonePlay(legacy", launcher)
        self.assertIn('GTA_COLLECTION_CACHE', launcher)
        self.assertIn('GTA_COLLECTION_USERFILES', launcher)
        self.assertIn("if (!Directory.Exists(leftover))", launcher)
        self.assertIn("Classic reads the prepared cache and DataPath in place.", launcher)
        self.assertIn("File.Copy(configSource, stagedConfig, true);", launcher)
        self.assertIn("StageInPlaceLoader(scratch, enabled);", launcher)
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
        self.assertIn("bool components = stock || available.Any", launcher)
        host = (ROOT / "src/mod_api/SettingsHost.cpp").read_text(encoding="utf-8")
        self.assertIn("ScrollMenuX(626)", host)
        self.assertIn("ScrollMenuX(628)", host)
        title = (ROOT / "src/mod_api/CampaignGameplayHost.cpp").read_text(encoding="utf-8")
        self.assertIn("Race'n'Chase", title)
        self.assertNotIn("re3 Extended", title)
        launch = (ROOT / "standalone/FirstLaunch.cs").read_text(encoding="utf-8")
        self.assertIn('RaceControl.Write(Root, "Game", "DataPath", original)', launch)
        self.assertNotIn("re3betamod.ini", launch)

    def test_docs_name_the_global_control_file(self):
        guide = (ROOT / "docs/BUILDING.md").read_text(encoding="utf-8")
        self.assertIn("race-n-chase.ini", guide)
        self.assertNotIn("re3betamod.ini", guide)


if __name__ == "__main__":
    unittest.main()
