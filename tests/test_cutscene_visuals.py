"""Verify the cutscene render hooks without a game install or a GPU."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from tools.collection.beta_visuals import patch_cutscene_borders


ROOT = Path(__file__).resolve().parents[1]


class CutsceneVisuals(unittest.TestCase):
    def test_stop_motion_samples_the_whole_held_frame(self):
        source = (ROOT / "src/mod_api/SmaaHost.cpp").read_text(encoding="utf-8")
        quad = source.split("void DrawHeld(", 1)[1].split("bool CameraCut(", 1)[0]
        self.assertIn("u[]{0.f,0.f,1.f,1.f},v[]{0.f,1.f,1.f,0.f}", quad)
        for axis, uv, size in (("X", "u", "w"), ("Y", "v", "h")):
            self.assertIn(f"RwIm2DVertexSetScreen{axis}(&quad[i],{uv}[i]*{size}+offset)", quad)
            self.assertIn(f"RwIm2DVertexSet{uv.upper()}(&quad[i],{uv}[i],1.f/nearClip)", quad)
        self.assertIn("rwRENDERSTATETEXTURERASTER,nil", quad.split("RwIm2DRenderIndexedPrimitive")[1])

    def test_blur_preference_does_not_skip_colour_pass(self):
        with TemporaryDirectory() as temp:
            src = Path(temp) / "src"
            (src / "core").mkdir(parents=True)
            (src / "renderer").mkdir()
            (src / "core/Camera.cpp").write_text(
                "if (CollectionFeatures::FusionFixes()) {\n\t\tconst auto frame = CDraw::FitCutscene")
            (src / "renderer/Draw.cpp").write_text("const float zoom = FitCutscene(aspect).zoom;")
            main = src / "core/main.cpp"
            main.write_text("CSprite2d::DrawRect(rect, fadeColor);\n"
                            "Re3PixelRender();\n"
                            "if(Re3SmaaCutsceneBlurEnabled())TheCamera.RenderMotionBlur();\n"
                            "Render2dStuff();\n")
            patch_cutscene_borders(src.parent)
            self.assertTrue(main.read_text().endswith(
                "Re3PixelRender();\nTheCamera.RenderMotionBlur();\nRender2dStuff();\n"))

    def test_world_colour_and_weather_follow_the_camera(self):
        patch = (ROOT / "tools/collection/iii-beta-visuals.patch").read_text(encoding="utf-8")
        added = "\n".join(line[1:] for line in patch.splitlines() if line.startswith("+"))
        sky = added.split("const bool worldSky =", 1)[1].split(";", 1)[0]
        self.assertIn("!scriptedIntro", sky)
        for mode in ("NONE", "LIGHT_SCENE", "CUT_SCENE"):
            self.assertIn("type == MOTION_BLUR_" + mode, sky)
        self.assertNotIn("CCutsceneMgr", sky)
        self.assertNotIn("ScreenReductionPercentage", sky)
        self.assertIn("betaFilterEnabled && worldSky && betaCloud", added)
        self.assertIn("cinematic ? MOTION_BLUR_CUT_SCENE : MOTION_BLUR_LIGHT_SCENE", added)
        self.assertIn("FindAttributesForCoors(TheCamera.GetPosition(), nil) & ATTRZONE_NORAIN", added)
        self.assertIn("!CWeather::bScriptsForceRain && CWeather::RainSheltered()", added)
        self.assertIn("if (RainSheltered())", added)
