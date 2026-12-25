import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class PortableSaveTests(unittest.TestCase):
    def test_standalone_state_lives_beside_the_install(self):
        launch = (ROOT / "standalone/FirstLaunch.cs").read_text(encoding="utf-8")
        self.assertIn('BetaAssets.CheckedPath(Root, "Open Beta")', launch)
        self.assertIn("MigrateLocalAppData", launch)
        self.assertIn("Original LocalAppData files were left in place.", launch)
        self.assertIn('edition == "GTA III Beta" ? "userfiles E3"', launch)
        self.assertIn('edition == "GTA III Beta Story" ? "userfiles Story" : "userfiles"', launch)
        self.assertIn('Path.Combine(".play", "re3"), "Clean re3"', launch)
        self.assertIn('Path.Combine(".cache", "Beta", "Demo"), "GTA III Beta"', launch)
        self.assertIn('Path.Combine(".cache", "Beta", "Story"), "GTA III Beta Story"', launch)
        self.assertNotIn(
            'BetaAssets.CheckedPath(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData)',
            launch,
        )

    def test_modes_keep_separate_userfiles_beside_the_executable(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn('stock ? "Clean " + edition.Engine :', launcher)
        self.assertIn('delivery ? "GTA III Beta" : edition.Name', launcher)
        self.assertIn("FirstLaunch.UserFiles(", launcher)
        self.assertIn('start.EnvironmentVariables["GTA_COLLECTION_USERFILES"] = saves;', launcher)
        notes = (ROOT / "standalone/Read Me.txt").read_text(encoding="utf-8")
        self.assertIn("Classic uses userfiles, Demo uses userfiles E3, and Story uses", notes)
        self.assertIn("userfiles Story", notes)
        guide = (ROOT / "docs/BUILDING.md").read_text(encoding="utf-8")
        self.assertIn("Classic reads and writes **userfiles** beside **re3.exe**", guide)
        self.assertIn("Demo uses **userfiles E3**", guide)
        self.assertIn("Story uses **userfiles Story**", guide)

    def test_leftover_sessions_are_recovered_on_standalone(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("#if PORTABLE_BETA || RNC_STANDALONE\n                BetaSession.Recover(legacy, editionProfile);", launcher)
        session = (ROOT / "tools/collection/BetaSession.cs").read_text(encoding="utf-8")
        self.assertIn("FirstLaunch.UserFilesForProfile(edition, lines[1])", session)
        self.assertIn("AdoptUnmarked", session)
        mount = (ROOT / "tools/collection/BetaMount.cs").read_text(encoding="utf-8")
        self.assertIn("A leftover session must not block the next shortcut launch.", mount)

    def test_standalone_does_not_move_userfiles_into_the_session(self):
        startup = (ROOT / "tools/collection/direct_beta.py").read_text(encoding="utf-8")
        self.assertIn('getenv("GTA_COLLECTION_USERFILES")', startup)
        self.assertIn("CollectionProfileRunning() ? std::filesystem::current_path()", startup)
        play = (ROOT / "tools/collection/DirectBeta.cs").read_text(encoding="utf-8")
        self.assertIn("Environment.CurrentDirectory = settings.WorkingDirectory;", play)
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("#if !RNC_STANDALONE\n                    if (Directory.Exists(saves)) Directory.Move(saves, sessionSaves);", launcher)
        self.assertNotIn(
            "if (Directory.Exists(saves)) Directory.Move(saves, sessionSaves);\n                    if (direct) mount.Started = true;",
            launcher,
        )
        graphics = (ROOT / "src/source/GraphicsBackend.cpp").read_text(encoding="utf-8")
        self.assertIn('std::getenv("GTA_COLLECTION_USERFILES")', graphics)
        host = (ROOT / "src/mod_api/MenuFlowHost.cpp").read_text(encoding="utf-8")
        self.assertIn('std::getenv("GTA_COLLECTION_USERFILES")', host)


if __name__ == "__main__":
    unittest.main()
