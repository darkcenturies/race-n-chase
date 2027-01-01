"""Keep native source files connected to the player, pack or QA build."""
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]


class SourceMapTests(unittest.TestCase):
    def test_native_inputs_are_accounted_for(self):
        destinations = {}
        inputs = set()
        maps = [*ROOT.glob("src/*/sources.txt"), ROOT / "mods/open_beta/sources.txt"]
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
        # Optional modules compile directly or through an upstream build.
        # Verify each explicit edge instead of exempting whole directories.
        for owner, files in {
            "cmake/NativeVulkan.cmake": ["src/rendering/vulkan/Msvc.h"],
            "src/unified/CMakeLists.txt": ["Host.cpp", "IiiPlayer.cpp", "GameData.cpp", "Discovery.cpp", "mods/PluginHost.cpp"],
            "src/unified/Host.cpp": ["GameData.h", "RncPlayer.h", "mods/PluginHost.h"],
            "src/unified/mods/PluginHost.h": ["mods/RncPluginApi.h"],
            "tools/unified/prepare_sa.py": ["SaPlayer.cpp"],
            "tools/unified/stories/CMakeLists.txt": ["stories/StoriesPlayer.cpp"],
            "tools/unified/vc/build.py": ["vc/VcPlayer.cpp"],
        }.items():
            definition = (ROOT / owner).read_text(encoding="utf-8")
            for item in files:
                path = (ROOT if item.startswith("src/") else ROOT / "src/unified") / item
                self.assertIn(path.name, definition)
                self.assertTrue(path.is_file())
                inputs.add(path)
        for folder in ("src", "mods/open_beta/native"):
            for path in (ROOT / folder).rglob("*"):
                if path.suffix in {".cpp", ".h", ".hpp", ".inc"}:
                    self.assertIn(path, inputs, f"No compiler input for {path}")
