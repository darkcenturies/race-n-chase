"""Run from an x64 MSVC developer shell with a prepared Chapters Vulkan base.

    python -B tests/chapters/test_vk_batch.py --base build/walk

No game process, display surface or swapchain is created. Exit 77 means the
first GPU could use the direct fallback but lacked the optional batch features.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=ROOT / "build/chapters")
    args = parser.parse_args()
    base = args.base.resolve()
    source, = (base / "deps/rnc-librw-vulkan").glob("*/src/vulkan")
    sys.path.insert(0, str(ROOT / "tools/story"))
    import VkBatch
    if not shutil.which("cl.exe"):
        parser.error("Use an x64 MSVC developer shell")
    with tempfile.TemporaryDirectory(dir=ROOT / "build", prefix="vk-test-") as directory:
        out = Path(directory)
        (out / "VkBatchShaders.inc").write_text(VkBatch.shaders(source / "shaders"))
        exe = out / "VkBatchTests.exe"
        subprocess.run(["cl.exe", "/nologo", "/MT", "/EHsc", "/std:c++20", "/O2",
                        "/DRNC_CORE_TRACE", "/I"+str(source / "ext/include"), "/I"+str(out),
                        "/I"+str(ROOT / "src/chapters/core"), "/Fe"+str(exe),
                        Path(__file__).with_name("VkBatchTests.cpp").resolve(),
                        base / "vulkan-1.lib"], check=True, cwd=out)
        env = os.environ.copy()
        env.pop("RNC_DISABLE_GPU_BATCH", None)
        env.pop("RNC_DISABLE_GPU_REPLAY", None)
        for option in (None, "RNC_DISABLE_GPU_REPLAY", "RNC_DISABLE_GPU_BATCH"):
            current = env.copy()
            if option:
                current[option] = "1"
            print(option or "Default device features", flush=True)
            result = subprocess.run([exe], cwd=out, env=current)
            if result.returncode:
                return result.returncode
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
