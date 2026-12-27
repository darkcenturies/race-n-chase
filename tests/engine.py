"""Inspect the actual Open Beta QA compiler inputs without launching a player."""
from functools import cache
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]


@cache
def staged():
    """Configure once per suite and keep only the compiler inputs in memory."""
    cache_dir = os.environ.get("RNC_CACHE_DIR", ROOT / "build/cache")
    with TemporaryDirectory() as work:
        subprocess.run(["cmake", "--preset", "open-beta-qa", "-B", work,
                        f"-DRNC_CACHE_DIR={cache_dir}"], check=True, cwd=ROOT)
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
