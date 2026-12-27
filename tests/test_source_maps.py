"""Keep native source files connected to the player, pack or QA build."""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]


class SourceMapTests(unittest.TestCase):
    def test_native_inputs_are_accounted_for(self):
        destinations = {}
        inputs = set()
        maps = [*ROOT.glob("src/*/sources.txt"), ROOT / "mods/open_beta/sources.txt",
                ROOT / "tests/qa/sources.txt"]
        for manifest in maps:
            for entry in manifest.read_text(encoding="utf-8").splitlines():
                if not entry or not entry[0].isalpha():
                    continue
                origin, target, *options = entry.split("|")
                key = target.casefold()
                self.assertNotIn(key, destinations, f"{target} already supplied by {destinations.get(key)}")
                destinations[key] = manifest
                if origin == "repo":
                    path = ROOT / options[0]
                    self.assertTrue(path.is_file(), f"Missing {path} in {manifest}")
                    inputs.add(path)

        # CMake adds the native entry point directly to the plain re3 target.
        inputs.add(ROOT / "src/engine/NativeEntry.cpp")
        for folder in ("src", "mods/open_beta/native", "tests/qa"):
            for path in (ROOT / folder).rglob("*"):
                if path.suffix in {".cpp", ".h", ".hpp", ".inc"}:
                    self.assertIn(path, inputs, f"No compiler input for {path}")
