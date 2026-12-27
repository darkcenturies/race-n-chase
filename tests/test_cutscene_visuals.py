"""Verify the cutscene render hooks without a game install or a GPU."""
from pathlib import Path
import unittest

from tests.engine import staged


ROOT = Path(__file__).resolve().parents[1]


class CutsceneVisuals(unittest.TestCase):
    def test_stop_motion_samples_the_whole_held_frame(self):
        source = (ROOT / "src/modloader/services/SmaaHost.cpp").read_text(encoding="utf-8")
        quad = source.split("void DrawHeld(", 1)[1].split("bool CameraCut(", 1)[0]
        self.assertIn("u[]{0.f,0.f,1.f,1.f},v[]{0.f,1.f,1.f,0.f}", quad)
        for axis, uv, size in (("X", "u", "w"), ("Y", "v", "h")):
            self.assertIn(f"RwIm2DVertexSetScreen{axis}(&quad[i],{uv}[i]*{size}+offset)", quad)
            self.assertIn(f"RwIm2DVertexSet{uv.upper()}(&quad[i],{uv}[i],1.f/nearClip)", quad)
        self.assertIn("rwRENDERSTATETEXTURERASTER,nil", quad.split("RwIm2DRenderIndexedPrimitive")[1])

    def test_blur_preference_does_not_skip_colour_pass(self):
        main = staged()["core/main.cpp"]
        passes = main.split("Re3PixelRender();")[1:]
        self.assertTrue(passes)
        for render in passes:
            self.assertRegex(render, r"^\s*Re3PixelRenderFlames\(\);\s*TheCamera.RenderMotionBlur\(\);")
            self.assertIn("Render2dStuff();", render)

    def test_world_colour_and_weather_follow_the_camera(self):
        files = staged()
        added = files["extras/postfx.cpp"] + files["renderer/Timecycle.cpp"] + files["renderer/Weather.cpp"]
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
