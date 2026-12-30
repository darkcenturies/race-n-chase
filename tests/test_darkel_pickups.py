"""The live cutscene service is relevant only for pickup rendering."""
from pathlib import Path
import unittest


class DarkelPickupTests(unittest.TestCase):
    def test_only_pickups_query_the_live_scene(self):
        patch = Path(__file__).resolve().parents[1] / "src/gameplay/upstream.patch"
        source = patch.read_text(encoding="utf-8")
        for method, pickup in (
            ("CEntity::PreRender", "IsObject() && ((CObject*)this)->bIsPickup"),
            ("CObject::Render", "bIsPickup"),
        ):
            with self.subTest(method=method):
                body = source.split(f"{method}(void)\n {{\n", 1)[1].split("\n@@", 1)[0]
                guard = f"if({pickup} && Re3DarkelCutsceneActive())return;"
                self.assertEqual(body.count("Re3DarkelCutsceneActive()"), 1)
                self.assertEqual(body.splitlines()[0].removeprefix("+").strip(), guard)
