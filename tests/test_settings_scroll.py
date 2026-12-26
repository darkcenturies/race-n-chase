import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def maximum(count, visible):
    return max(0, count - max(1, visible))


def shift(first, count, visible, delta):
    return min(max(first + delta, 0), maximum(count, visible))


def from_fraction(count, visible, fraction):
    fraction = min(max(fraction, 0.0), 1.0)
    return int(fraction * maximum(count, visible) + 0.5)


def keep_visible(selected, first, visible, count):
    if count <= 0:
        return 0
    selected = min(max(selected, 0), count - 1)
    visible = max(1, visible)
    if selected == count - 1:
        return selected
    if selected < first:
        return first
    if selected >= first + visible:
        return min(count - 1, first + visible - 1)
    return selected


class SettingsScrollTests(unittest.TestCase):
    def test_graphics_display_and_pixel_pages_can_scroll(self):
        self.assertEqual(maximum(10, 8), 2)
        self.assertEqual(maximum(14, 8), 6)
        self.assertEqual(maximum(18, 8), 10)
        self.assertEqual(shift(0, 10, 8, 1), 1)
        self.assertEqual(shift(2, 10, 8, 1), 2)
        self.assertEqual(from_fraction(18, 8, 1.0), 10)
        self.assertEqual(keep_visible(0, 2, 8, 10), 2)
        self.assertEqual(keep_visible(9, 0, 8, 10), 9)

    def test_engine_patch_wires_settings_scroll_input(self):
        settings = (ROOT / "tools/source_val_settings.py").read_text(encoding="utf-8")
        host = (ROOT / "src/mod_api/SettingsHost.cpp").read_text(encoding="utf-8")
        header = (ROOT / "src/mod_api/SettingsScroll.h").read_text(encoding="utf-8")
        patch = (ROOT / "tools/collection/iii-list.patch").read_text(encoding="utf-8")
        self.assertIn("SettingsScroll.h", settings)
        self.assertIn("Re3SettingsScrollInput(*this)", settings)
        self.assertIn("!Re3SettingsPageActive()", settings)
        self.assertIn("bool Re3SettingsScrollInput", host)
        self.assertIn("GetMouseWheelUp()", host)
        self.assertIn("GetMouseWheelDown()", host)
        self.assertLess(patch.index("if(CollectionModMenu::Scroll(m_nCurrScreen))return;"),
                        patch.index("if(Re3SettingsScrollInput(*this))return;"))
        self.assertIn("CenteredMenuX", header)
        self.assertIn("NativeListScreen", host)
        self.assertNotIn("MENUPAGE_DISPLAY_SETTINGS?14:12", host)
        self.assertIn("std::max(1,Re3SettingsVisibleRows(12))", host)
        self.assertEqual(maximum(14, 12), 2)
        self.assertNotIn("ScrollLeft*float(SCREEN_WIDTH)/640.f", host)
        self.assertIn("ScrollFromFraction", header)
        self.assertIn("Re3SettingsVisibleRowsFor(screen, 12)", patch)
        self.assertIn("if(Re3SettingsScrollInput(*this))return;", patch)
        self.assertIn("ScrollMenuX(626)", host)
        self.assertIn("ScrollMenuY(64)", host)

    def test_widescreen_scrollbar_uses_the_centred_canvas(self):
        def centred(ref, width, height):
            scale = height / 480.0
            return (width - 640.0 * scale) * 0.5 + ref * scale

        self.assertAlmostEqual(centred(626, 1440, 1080), 1408.5)
        self.assertAlmostEqual(centred(626, 2560, 1440), 2198.0)
        self.assertAlmostEqual(centred(640, 2560, 1440), 2240.0)
        self.assertGreater(626 * 2560 / 640.0 - centred(626, 2560, 1440), 300.0)


if __name__ == "__main__":
    unittest.main()
