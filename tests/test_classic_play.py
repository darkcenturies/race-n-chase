import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ClassicPlayTests(unittest.TestCase):
    def test_classic_lists_the_full_mod_catalog(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertNotIn('edition.IsClean && scope != "shared"', launcher)
        self.assertNotIn('"Manual Reload", "FusionFix for re3", "Long RC Antennas"', launcher)
        guide = (ROOT / "docs/BUILDING.md").read_text(encoding="utf-8")
        self.assertIn("Modifications still lists the full catalog", guide)
        self.assertNotIn("bypass discovery", guide)

    def test_classic_hud_and_fonts_follow_the_mod_switch(self):
        features = (ROOT / "tools/collection/CollectionFeatures.h").read_text(encoding="utf-8")
        self.assertIn('Component("e3-hud", false)', features)
        self.assertIn('Component("e3-fonts", false)', features)
        self.assertNotIn('(IiiBeta() || BetaStory()) && Component("e3-hud"', features)
        self.assertNotIn('(IiiBeta() || BetaStory()) && Component("e3-fonts"', features)

    def test_only_the_shared_beta_preset_enables_the_hud(self):
        preset = (ROOT / "mods/open_beta/profiles/Beta.ini").read_text()
        shared = preset.split("[Profiles.Beta.IncludeMods]")[1].split("[")[0].splitlines()
        self.assertIn("e3-hud", shared)
        self.assertEqual(preset.splitlines().count("e3-hud"), 1)
        self.assertNotIn("e3-fonts", preset.splitlines())

    def test_radio_fallback_and_camera_probe(self):
        verify = (ROOT / "tools/collection/BetaVerification.inc").read_text()
        self.assertIn("RwFrameGetMatrix(RwCameraGetFrame(Scene.camera))", verify)
        self.assertIn("radios == 9", verify)
        prepare = (ROOT / "tools/collection/prepare_gta2000.py").read_text()
        self.assertIn("FE_RADIO1, FE_RADIO2, FE_RADIO5, FE_RADIO7, FE_RADIO8", prepare)
        self.assertIn("RwTextureAddRef(logo)", prepare)

    def test_missing_radio_art_falls_back_on_every_profile(self):
        prepare = (ROOT / "tools/collection/prepare_gta2000.py").read_text(encoding="utf-8")
        self.assertIn("if (texture && RwTextureGetRaster(texture))", prepare)
        self.assertNotIn("!CollectionFeatures::BetaStory() || (texture && RwTextureGetRaster(texture))", prepare)

    def test_photo_mode_keeps_the_free_camera(self):
        prepare = (ROOT / "tools/collection/prepare_gta2000.py").read_text(encoding="utf-8")
        self.assertIn("!CPhotoMode::IsPhotoModeEnabled()", prepare)
        self.assertIn("patch_photo_camera(engine_root)", prepare)

    def test_motion_blur_history_always_decays(self):
        timing = (ROOT / "src/BlurTiming.hpp").read_text(encoding="utf-8")
        self.assertIn("if (history >= 1.0) history = 0.999;", timing)
        self.assertNotIn("return {0.0, 1.0};", timing)
        self.assertNotIn("const double history = overlay", timing)
        blur = (ROOT / "tools/collection/iii-gameplay-blur.patch").read_text(encoding="utf-8")
        self.assertIn("+    if(gameplay)\n+        blur = 0;", blur)

    def test_classic_lists_beta_and_story_mods(self):
        launcher = (ROOT / "tools/collection/Collection.cs").read_text(encoding="utf-8")
        self.assertIn("!edition.IsClean && BetaJobs.StoryOnly(id)", launcher)
        self.assertIn("!edition.IsClean && id == \"beta-pager\"", launcher)

    def test_beta_enables_longer_loading_and_cutscene_settings(self):
        preset = (ROOT / "mods/open_beta/profiles/Beta.ini").read_text(encoding="utf-8")
        self.assertIn("e3-loading-hold", preset.split("[Profiles.Beta.IncludeMods]")[1].split("[")[0])
        portable = (ROOT / "tools/collection/PortableBeta.cs").read_text(encoding="utf-8")
        self.assertIn("# loading-hold-v1", portable)
        prepare = (ROOT / "tools/collection/prepare_gta2000.py").read_text(encoding="utf-8")
        self.assertIn("patch_cutscene_settings(engine_root)", prepare)
        host = (ROOT / "src/mod_api/SmaaHost.cpp").read_text(encoding="utf-8")
        self.assertIn("PresentStopMotion()", host)
        self.assertIn("Re3CutsceneBlur", host)


if __name__ == "__main__":
    unittest.main()
