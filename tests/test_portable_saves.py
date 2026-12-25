import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class PortableSaveTests(unittest.TestCase):
    def test_standalone_state_lives_beside_the_install(self):
        launch = (ROOT / "standalone/FirstLaunch.cs").read_text(encoding="utf-8")
        self.assertIn('BetaAssets.CheckedPath(Root, "Open Beta")', launch)
        self.assertIn("MigrateLocalAppData", launch)
        self.assertIn("Original LocalAppData files were left in place.", launch)
        self.assertIn('Path.Combine(".play", "re3"), "Clean re3"', launch)
        self.assertIn('Path.Combine(".cache", "Beta", "Demo"), "GTA III Beta"', launch)
        self.assertIn('Path.Combine(".cache", "Beta", "Story"), "GTA III Beta Story"', launch)
        self.assertNotIn(
            'BetaAssets.CheckedPath(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData)',
            launch,
        )

    def test_modes_keep_separate_profile_folders(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn('stock ? "Clean " + edition.Engine :', launcher)
        self.assertIn('delivery ? "GTA III Beta" : edition.Name', launcher)
        notes = (ROOT / "standalone/Read Me.txt").read_text(encoding="utf-8")
        self.assertIn(r"Open Beta\profiles\Clean re3", notes)
        self.assertIn(r"Open Beta\profiles\GTA III Beta", notes)
        self.assertIn(r"Open Beta\profiles\GTA III Beta Story", notes)

    def test_leftover_sessions_are_recovered_on_standalone(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("#if PORTABLE_BETA || RNC_STANDALONE\n                BetaSession.Recover(legacy, editionProfile);", launcher)
        self.assertIn("#if PORTABLE_BETA || RNC_STANDALONE\n                    BetaSession.Remember(scratch, profile);", launcher)
        session = (ROOT / "tools/collection/BetaSession.cs").read_text(encoding="utf-8")
        self.assertIn("AdoptUnmarked", session)
        mount = (ROOT / "tools/collection/BetaMount.cs").read_text(encoding="utf-8")
        self.assertIn("A leftover session must not block the next shortcut launch.", mount)

    def test_engine_still_uses_the_session_userfiles_folder(self):
        startup = (ROOT / "tools/collection/direct_beta.py").read_text(encoding="utf-8")
        self.assertIn("CollectionProfileRunning() ? std::filesystem::current_path()", startup)
        play = (ROOT / "tools/collection/DirectBeta.cs").read_text(encoding="utf-8")
        self.assertIn("Environment.CurrentDirectory = settings.WorkingDirectory;", play)
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn('string saves = Path.Combine(profile, "userfiles");', launcher)
        self.assertIn("if (Directory.Exists(saves)) Directory.Move(saves, sessionSaves);", launcher)


if __name__ == "__main__":
    unittest.main()
