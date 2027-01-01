import unittest
from pathlib import Path

from tests.engine import staged

ROOT = Path(__file__).resolve().parents[1]


class ClassicPlayTests(unittest.TestCase):
    def test_profile_content_stays_out_of_shared_sources(self):
        for name in ("src/platform/upstream.patch", "src/renderer/WorldBindings.h",
                     "src/engine/CollectionModMenu.cpp", "src/engine/upstream.patch",
                     "src/gameplay/upstream.patch", "src/renderer/upstream.patch",
                     "src/engine/HudHost.cpp", "mods/open_beta/Collection.cs",
                     "src/engine/CollectionFeatures.h", "src/engine/integration/StoryLoadingSwitch.h"):
            text = (ROOT / name).read_text(encoding="utf-8")
            if name.endswith(".patch"):
                text = "\n".join(line for line in text.splitlines() if line.startswith("+"))
            for literal in ("lodroad_se_18", "MI_MANANA-MI_FIRST_VEHICLE",
                            "GTA_COLLECTION_NATIVE_GTA2000", "GTA_COLLECTION_LEGACY_MASKS", "PORTABLE_BETA",
                            "main_freeroam.scm", "freeroam_miami.scm",
                            "collection-live/alpha-", "collection-live/g2k-",
                            "collection-live/world-behaviour/", "collection-live/vc-beta-"):
                self.assertNotIn(literal, text, name)


    def test_registration_is_owned_by_profile_tables(self):
        launcher = ROOT / "mods/open_beta"
        managed = (launcher / "Collection.cs").read_text(encoding="utf-8")
        self.assertNotIn('new Edition("', managed)
        self.assertNotIn('edition.Name == "GTA 2000"', managed)
        self.assertNotIn("bool betaNative =", managed)
        catalog = (launcher / "data/launcher.tsv").read_text(encoding="utf-8")
        self.assertIn("edition\tGTA 2000\tre3\tmodpack\t", catalog)
        self.assertIn("route\t--demo\t", catalog)
        self.assertIn("route\t--story\t", catalog)

    def test_classic_lists_the_full_mod_catalog(self):
        launcher = (ROOT / "mods/open_beta/Collection.cs").read_text(encoding="utf-8")
        self.assertNotIn('edition.IsClean && scope != "shared"', launcher)
        self.assertNotIn('"Manual Reload", "FusionFix for re3", "Long RC Antennas"', launcher)
        guide = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("Modifications still lists the full catalog", guide)
        self.assertNotIn("bypass discovery", guide)

    def test_classic_hud_and_fonts_follow_the_mod_switch(self):
        features = staged()["core/CollectionFeatures.h"]
        table = (ROOT / "mods/open_beta/data/features.tsv").read_text().splitlines()
        for role, owner in (("BetaHud", "e3-hud"), ("BetaFonts", "e3-fonts")):
            self.assertIn(f'component\t{role}\t{owner}', table)
            self.assertIn(f'static bool enabled = FeatureEnabled("{role}");', features)

    def test_only_the_shared_beta_preset_enables_the_hud(self):
        preset = (ROOT / "mods/open_beta/profiles/Beta.ini").read_text()
        shared = preset.split("[Profiles.Beta.IncludeMods]")[1].split("[")[0].splitlines()
        self.assertIn("e3-hud", shared)
        self.assertEqual(preset.splitlines().count("e3-hud"), 1)
        self.assertNotIn("e3-fonts", preset.splitlines())

    def test_radio_fallback(self):
        frontend = staged()["core/Frontend.cpp"]
        self.assertIn("Re3CampaignRadioArt(i)", frontend)
        radio = (ROOT / "mods/open_beta/data/radio.tsv").read_text(encoding="utf-8")
        self.assertIn("art\t1\t2\t5\t7\t8\t3\t4\t6\t9\t0", radio.splitlines())
        self.assertIn("RwTextureAddRef(logo)", frontend)

    def test_missing_radio_art_falls_back_on_every_profile(self):
        music = staged()["audio/MusicManager.cpp"]
        self.assertIn("if (texture && RwTextureGetRaster(texture))", music)
        self.assertNotIn("!CollectionFeatures::BetaStory() || (texture && RwTextureGetRaster(texture))", music)

    def test_photo_mode_keeps_the_free_camera(self):
        camera = staged()["core/Cam.cpp"]
        self.assertIn("!CPhotoMode::IsPhotoModeEnabled()", camera)
        self.assertIn("Re3FirstPersonCinematic(ped,cinematicAction", camera)

    def test_motion_blur_history_always_decays(self):
        timing = (ROOT / "src/engine/BlurTiming.hpp").read_text(encoding="utf-8")
        self.assertIn("if (history >= 1.0) history = 0.999;", timing)
        self.assertNotIn("return {0.0, 1.0};", timing)
        self.assertNotIn("const double history = overlay", timing)
        blur = staged()["extras/postfx.cpp"]
        self.assertIn("    if(gameplay)\n        blur = 0;", blur)

    def test_classic_lists_beta_and_story_mods(self):
        launcher = (ROOT / "mods/open_beta/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("!edition.IsClean && BetaJobs.StoryOnly(id)", launcher)
        self.assertIn("!edition.IsClean && Launcher.Restricted(edition, id)", launcher)
        rules = (ROOT / "mods/open_beta/data/launcher.tsv").read_text(encoding="utf-8")
        self.assertIn("exclusive\tGTA III Beta\tbeta-pager", rules.splitlines())

    def test_beta_enables_longer_loading_and_cutscene_settings(self):
        preset = (ROOT / "mods/open_beta/profiles/Beta.ini").read_text(encoding="utf-8")
        self.assertIn("e3-loading-hold", preset.split("[Profiles.Beta.IncludeMods]")[1].split("[")[0])
        portable = (ROOT / "mods/open_beta/PortableBeta.cs").read_text(encoding="utf-8")
        self.assertIn("# loading-hold-v1", portable)
        # Direct Demo has already drawn the loading art in GS_INIT_ONCE.
        self.assertIn('LongerLoadingScreens() && !CollectionFeatures::Enabled("GTA_COLLECTION_DELIVERY")',
                      staged()["skel/win/win.cpp"])
        menu = staged()["core/MenuScreensCustom.cpp"]
        self.assertIn('&Re3CutsceneBlur, "Cutscenes", "Blur"', menu)
        host = (ROOT / "src/modloader/services/SmaaHost.cpp").read_text(encoding="utf-8")
        self.assertIn("PresentStopMotion()", host)
        self.assertIn("Re3CutsceneBlur", host)


if __name__ == "__main__":
    unittest.main()
