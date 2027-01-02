"""Windowless HUD tests for an x64 MSVC developer shell."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

VERTEX = """#version 450
layout(location=0) in vec2 pos;
layout(location=1) in vec4 color;
layout(location=0) out vec4 paint;
void main() { gl_Position=vec4(pos,0,1); paint=color; }
"""
FRAGMENT = """#version 450
layout(location=0) in vec4 paint;
layout(location=0) out vec4 pixel;
void main() { pixel=paint; }
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=ROOT / "build/chapters")
    args = parser.parse_args()
    base = args.base.resolve()
    include, = (base / "deps/rnc-librw-vulkan").glob("*/src/vulkan/ext/include")
    compiler = os.environ.get("GLSLANG_VALIDATOR") or shutil.which("glslangValidator") or (
        ROOT / "build/unified-sa/compiler/bin/glslang.exe")
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="hud-test-") as directory:
        out = Path(directory)
        for stage, source in (("Vert", VERTEX), ("Frag", FRAGMENT)):
            shader = out / ("hud." + stage.lower())
            shader.write_text(source)
            subprocess.run([compiler, "-V", "--vn", "hud" + stage, "-o",
                            out / ("Hud" + stage + ".inc"), shader], check=True)
        exe = out / "HudCacheTests.exe"
        subprocess.run(["cl.exe", "/nologo", "/W4", "/WX", "/O2", "/std:c++20", "/EHsc",
                        "/DRNC_TEST_HUD_VULKAN", "/DRNC_TEST_HUD_LAYER_GPU", "/I"+str(include),
                        "/I"+str(ROOT / "src/chapters/core"), "/I"+str(out), "/Fe"+str(exe),
                        Path(__file__).with_name("HudCacheTests.cpp").resolve(), base / "vulkan-1.lib"],
                       cwd=out, check=True)
        env = os.environ.copy()
        env.pop("RNC_DISABLE_HUD_CACHE", None)
        env.pop("RNC_DISABLE_HUD_LAYERS", None)
        env.pop("RNC_DISABLE_PARTICLE_REPLAY", None)
        subprocess.run([exe], cwd=out, check=True, env=env)


if __name__ == "__main__":
    main()
