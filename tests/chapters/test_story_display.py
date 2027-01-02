"""Verify the shared settings template and update policy without a game install."""
import configparser
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/story"))
import stage


class Deployment(unittest.TestCase):
    def test_create_once(self):
        template = ROOT / "tools/story/display.ini"
        config = configparser.ConfigParser()
        config.read(template)
        self.assertEqual(config["Display"]["Window"], "Desktop")
        self.assertEqual(config["Display"].getint("FrameLimit"), 165)
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            game = folder / "test"
            game.mkdir()
            for item in ("chapters.json", "shelf.json", "selector.json", "menu.ini", "SDL2.dll"):
                (game / item).touch()
            saved = game / "userfiles" / "example" / "settings" / "display.ini"
            saved.parent.mkdir(parents=True)
            saved.write_bytes(b"per-profile")
            shared = game / "display.ini"
            with patch.object(stage, "additions", return_value=[(template, Path("display.ini"))]):
                stage.stage(game, folder)
                self.assertEqual(shared.read_bytes(), template.read_bytes())
                custom = b"[Display]\nWindow=Chapter\nFrameLimit=0\n"
                shared.write_bytes(custom)
                stage.stage(game, folder)
                self.assertEqual(shared.read_bytes(), custom)
                self.assertEqual(saved.read_bytes(), b"per-profile")


if __name__ == "__main__":
    unittest.main()
