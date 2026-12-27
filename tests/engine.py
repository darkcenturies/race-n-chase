"""Inspect the actual Open Beta compiler inputs without launching a player."""
from functools import cache
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]


@cache
def staged(automation=None):
    """Configure once per suite and keep only the compiler inputs in memory."""
    cache_dir = os.environ.get("RNC_CACHE_DIR", ROOT / "build/cache")
    with TemporaryDirectory() as work:
        options = ["-DRNC_QA=ON", f"-DRNC_QA_ROOT={automation}"] if automation else []
        # Windows drops empty Git config values when earlier tests restore
        # the environment. Pass Python's complete snapshot to the build.
        subprocess.run(["cmake", "--preset", "open-beta", "-B", work, *options,
                        f"-DRNC_CACHE_DIR={cache_dir}"], check=True, cwd=ROOT, env=os.environ.copy())
        tree = Path(work) / "source"
        src = tree / "engine/src"
        files = {path.relative_to(src).as_posix(): path.read_text(encoding="latin1")
                 for path in src.rglob("*") if path.suffix in {".cpp", ".inc", ".h", ".rc"}}
        for name in ("engine/vendor/librw/src/d3d/d3d8.cpp",
                     "engine/vendor/librw/src/d3d/d3dimmed.cpp",
                     "engine/vendor/librw/src/d3d/d3ddevice.cpp",
                     "modloader/src/plugins/gta3/std.stream/backend.cpp"):
            files[name] = (tree / name).read_text(encoding="latin1")
        return files
