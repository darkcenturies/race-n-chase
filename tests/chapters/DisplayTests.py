"""Run in the x64 MSVC developer shell with the Chapters SDL dependency."""
from pathlib import Path
import argparse
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=root / "build/chapters")
    args = parser.parse_args()
    sdl, = (args.base.resolve() / "deps/rnc-sdl").glob("SDL2-*")
    core = root / "src/chapters/core"
    lib = sdl / "lib/x64"
    with tempfile.TemporaryDirectory(dir=root / "build") as directory:
        out = Path(directory)
        exe = out / "display.exe"
        subprocess.run(["cl", "/nologo", "/W4", "/WX", "/O2", "/EHsc", "/std:c++20", "/MT",
                        "/I" + str(core), "/I" + str(sdl / "include"), "/Fe" + str(exe),
                        Path(__file__).resolve().with_suffix(".cpp"), core / "Display.cpp",
                        lib / "SDL2.lib", "user32.lib"], cwd=out, check=True)
        invalid = out / "bad.ini"
        invalid.write_text("[Display]\nWindow=Other\nFrameLimit=165x\nVSync=11\n")
        custom = out / "custom.ini"
        custom.write_text("[Display]\nWindow=Chapter\nFrameLimit=0\nVSync=1\n")
        subprocess.run([exe, root / "tools/story/display.ini", invalid, custom], cwd=out, check=True,
                       env={**os.environ, "PATH": str(lib) + os.pathsep + os.environ["PATH"]}, timeout=15)


if __name__ == "__main__":
    main()
