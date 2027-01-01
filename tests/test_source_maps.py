"""Keep native source files connected to the player, pack or QA build."""
from pathlib import Path
import ast
import re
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
            "src/unified/Host.cpp": ["GameData.h", "RncPlayer.h"],
            "src/unified/mods/PluginHost.cpp": ["mods/PluginHost.h"],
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
        # Follow the optional chapter and selector targets and their local
        # includes. Every discovered input must lead back to a build edge.
        trees = [ROOT / "src" / name for name in ("chapters", "unified")]
        for tree in trees:
            for cmake in tree.rglob("CMakeLists.txt"):
                code = re.sub(r"#.*", "", cmake.read_text(encoding="utf-8"))
                for item in re.findall(r'[\w./-]+\.cpp\b', code):
                    path = (cmake.parent / item).resolve()
                    if path.is_file() and any(path.is_relative_to(t) for t in trees):
                        inputs.add(path)
        for owner, name in (("tools/story/story_link.py", "chapters/NativeStory.cpp"),
                            ("src/unified/iii.patch", "unified/WorldStep.inc")):
            self.assertIn(Path(name).name, (ROOT / owner).read_text())
            inputs.add(ROOT / "src" / name)
        core = ROOT / "src/chapters/core"
        recipe = ast.parse((ROOT / "tools/story/shared.py").read_text())
        systems, = (ast.literal_eval(node.value) for node in recipe.body
                    if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "systems"
                                                          for t in node.targets))
        for module in systems:
            path = (core / (module + ".cpp")).resolve()
            self.assertTrue(path.is_file() and any(path.is_relative_to(t) for t in trees), path)
            inputs.add(path)
        pending = [path for path in inputs if any(path.is_relative_to(t) for t in trees)]
        while pending:
            path = pending.pop()
            for item in re.findall(r'^\s*#\s*include\s+"([^"]+)"', path.read_text(encoding="utf-8"), re.M):
                for base in (path.parent, *trees):
                    header = (base / item).resolve()
                    if header.is_file() and any(header.is_relative_to(t) for t in trees):
                        if header not in inputs:
                            inputs.add(header)
                            pending.append(header)
                        break
        for folder in ("src", "mods/open_beta/native"):
            for path in (ROOT / folder).rglob("*"):
                if path.suffix in {".cpp", ".h", ".hpp", ".inc"}:
                    self.assertIn(path, inputs, f"No compiler input for {path}")
