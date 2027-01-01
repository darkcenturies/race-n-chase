"""Run windowless Vulkan checks with the same compiler and bindings as Chapters.

From the x64 MSVC developer prompt, run python -B tests/chapters/OcclusionDepthTests.py.
Requires the existing Chapters build inputs, Vulkan loader and a graphics+compute device.
"""
from pathlib import Path
import argparse
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/story"))
import occlusioncore


def test_depth(base=None):
    build = ROOT / "build"
    core = ROOT / "src/chapters/core"
    base = base.resolve() if base else build / "walk"
    include, = (base / "deps/rnc-librw-vulkan").glob("*/src/vulkan/ext/include")
    loader = base / "vulkan-1.lib"
    with tempfile.TemporaryDirectory(dir=build, prefix="occlusion-test-") as directory:
        out = Path(directory)
        flags = ["cl.exe", "/nologo", "/W4", "/WX", "/O2", "/fp:precise", "/MT", "/EHsc",
                 "/DNDEBUG", "/std:c++20", "/I" + str(core), "/I" + str(include), "/I" + str(out)]
        for hosted in (False, True):
            print("Hosted" if hosted else "Direct", flush=True)
            occlusioncore.shaders(core, out, hosted_layout=hosted)
            define = ["/DRNC_TEST_HOSTED"] if hosted else []
            subprocess.run([*flags, *define, "/Fe:depth.exe", core / "OcclusionCore.cpp",
                            Path(__file__).resolve().with_suffix(".cpp"), loader], cwd=out, check=True)
            subprocess.run([out / "depth.exe"], cwd=out, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path)
    test_depth(parser.parse_args().base)
