from pathlib import Path
import re,unittest


class TowerWindows(unittest.TestCase):
    def test_tower_masks_stay_inside_glass(self):
        source = (Path(__file__).resolve().parents[1] / "src/engine/shared/FacadeWindowLayouts.h").read_text()
        # Exclude the posts and floor rails measured on the classic PC textures.
        for name, posts, rails, count in [
            ("darkersky256", [2, 14, 27, 39, 52, 64, 77, 90, 102, 115, 127], [11, 33, 45, 60, 72, 87, 99, 114], 40),
            ("skyblueb128", [3, 18, 34, 50, 65, 80, 96, 111, 126], [4, 29, 35, 61, 67, 94, 99, 126], 32),
            ("comsky128", [10, 21, 32, 43, 54, 62, 74, 85, 96, 107, 118], [10, 32, 47, 68, 87, 109], 33),
            ("lower2_256", [10, 40, 49, 79, 88, 118], [26, 37, 66, 78, 114], 9),
        ]:
            lod = {"darkersky256": "darkersky64", "skyblueb128": "skyblueblod",
                   "comsky128": "comsky64", "lower2_256": "skyscrp26b_1"}[name]
            def layout(key):
                return re.search(r'\{"' + key + r'",[^{}]+(\{\{.*?\}\})', source, re.S)[1]
            with self.subTest(texture=name):
                self.assertEqual(layout(name), layout(lod))
                panes = set()
                for grid in re.findall(r'\{([^{}]+)\}', layout(name)):
                    x, y, dx, dy, w, h, cols, rows, *options = map(int, grid.split(','))
                    for col in range(cols):
                        for row in range(rows):
                            tenths = options[1] if len(options) > 1 else 0
                            left = x + dx * col + (tenths * col + 5) // 10
                            top = y + dy * row
                            if name == "darkersky256":
                                self.assertLessEqual(abs(left + w / 2 - (posts[col] + posts[col + 1]) / 2), 0.5)
                            self.assertTrue(set(posts).isdisjoint(range(left, left + w)))
                            self.assertTrue(set(rails).isdisjoint(range(top, top + h)))
                            panes.add((left, top))
                self.assertEqual(len(panes), count)
