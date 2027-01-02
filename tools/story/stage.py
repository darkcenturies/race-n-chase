"""Stage the story additions into an existing local Chapters build."""
from pathlib import Path
import argparse
import hashlib
import shutil

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"
OPENAL_SHA256 = "fb9b41152b4ea19cc03597a11d4c4581b6f3e0bb5080057dc4e2c566c7ee70f6"


def additions(sa, work):
    audio = sa / "OpenAL32.dll"
    if hashlib.sha256(audio.read_bytes()).hexdigest() != OPENAL_SHA256:
        raise ValueError("Expected the tested x64 OpenAL Soft runtime with callback buffers")
    yield audio, Path(audio.name)
    for name in ("OpenAL", "SDL", "ModernCore", "librw", "reSA"):
        license_file = sa / "licenses" / (name + ".txt")
        yield license_file, Path("support/sa-pc/licenses") / license_file.name
    for target, layout, notice in (("vc", "vc-pc", "reVC"), ("openlcs", "lcs-pc", "reLCS")):
        folder = BUILD / ("unified-" + target) / "engines" / target
        support = Path("support") / layout
        for name in ("librw-license.txt", notice + "-notice.md"):
            yield folder / name, support / name
        files = folder / "gamefiles"
        if not files.is_dir():
            raise FileNotFoundError(files)
        for file in files.rglob("*"):
            if file.is_file() and file.suffix.lower() in {".dat", ".gxt", ".txd", ".txt"}:
                yield file, support / file.relative_to(files)
    for rule in (ROOT / "tools/chapters/support").glob("*/fallbacks.tsv"):
        yield rule, rule.relative_to(ROOT / "tools/chapters")
    yield ROOT / "tools/story/display.ini", Path("display.ini")
    yield ROOT / "docs/Chapters.md", Path("Chapters.md")
    yield work / "reGTA.exe", Path("reGTA.exe")


def stage(game, sa, work=BUILD / "story-link"):
    for name in ("chapters.json", "shelf.json", "selector.json", "menu.ini", "SDL2.dll"):
        if not (game / name).is_file():
            raise FileNotFoundError(game / name)
    if (game / "engines").exists() or any(game.rglob("player.dll")):
        raise ValueError("Select a standalone chapter build")
    files = list(additions(sa, work))
    for src, relative in files:
        if not src.is_file():
            raise FileNotFoundError(src)
        dest = game / relative
        if not dest.resolve().is_relative_to(game.resolve()):
            raise ValueError(dest)
        if relative.parts[0] == "support" and dest.exists() and dest.read_bytes() != src.read_bytes():
            raise ValueError(f"Existing support file differs: {dest}")
    for src, relative in files:
        dest = game / relative
        dest.parent.mkdir(exist_ok=True, parents=True)
        if relative == Path("display.ini") and dest.is_file():
            continue  # Preserve shared user preferences on updates.
        if dest.exists() and dest.read_bytes() == src.read_bytes():
            continue
        shutil.copyfile(src, dest)
        if dest.read_bytes() != src.read_bytes():
            raise OSError(dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--sa-runtime", type=Path, required=True)
    parser.add_argument("--work", type=Path, default=BUILD / "story-link")
    args = parser.parse_args()
    stage(args.game, args.sa_runtime, args.work.resolve())
