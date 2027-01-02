"""Headless Vulkan sampler timing test for an x64 MSVC developer shell."""
from pathlib import Path
import argparse
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(base):
    core = ROOT / "src/chapters/core"
    include, = (base / "deps/rnc-librw-vulkan").glob("*/src/vulkan/ext/include")
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="mip-test-") as directory:
        out = Path(directory)
        for test in ("TexturePolicyTests", "TextureTimingTests"):
            exe = out / (test + ".exe")
            subprocess.run(["cl", "/nologo", "/W4", "/WX", "/O2", "/EHsc", "/std:c++20", "/MT",
                            "/I" + str(core), "/I" + str(include), "/Fe" + str(exe),
                            Path(__file__).resolve().with_name(test + ".cpp"), base / "vulkan-1.lib"],
                           cwd=out, check=True)
            subprocess.run([exe], cwd=out, check=True, timeout=30)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=ROOT / "build/walk")
    run(parser.parse_args().base.resolve())
