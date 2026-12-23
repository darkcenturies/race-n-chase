"""Install the owner's original timecycle in both GTA III Beta profiles."""
import argparse
import hashlib
from pathlib import Path
from tempfile import TemporaryDirectory

TABLE = Path(__file__).resolve().parents[2] / "game/modloader/gta-2k-timecycles/beta.dat"
SHA = "a7b078c279b21b2ede4056c4676383782e77cbbaa6752a66d2b110177ff01588"
# Stable storage keys for Beta Demo and Beta respectively.
EDITION = "GTA III Beta"
STORY = "GTA III Beta Story"
ID = "e3-weather"
NAME = "E3 Weather"
OLD = ('<mod schema="1" id="e3-weather" name="E3 Weather" engines="re3" '
       'layout="replacements" needs="iii-beta-demo" componentOf="iii-beta-demo" defaultEnabled="true" />\n')
MANIFEST = ('<mod schema="1" id="e3-weather" name="Beta Timecycle" engines="re3" '
            'layout="replacements" defaultEnabled="true" />\n')


def profiles(root, conflicts):
    for edition in (EDITION, STORY):
        profile = root / "profiles" / edition / "enabled-mods.txt"
        if not profile.exists() and edition == STORY:
            continue  # The launcher supplies defaults on first play.
        if conflicts.intersection(profile.read_text("utf-8-sig").splitlines()):
            raise ValueError(f"Conflicting Alpha replacements in {profile}")
        yield profile


def enable(profile, ids):
    raw = profile.read_bytes()
    missing = [key.encode() for key in ids if key not in raw.decode("utf-8-sig").splitlines()]
    if missing:
        newline = b"\r\n" if b"\r\n" in raw else b"\n"
        with TemporaryDirectory(dir=profile.parent) as temp:
            staged = Path(temp) / profile.name
            staged.write_bytes(raw + (b"" if raw.endswith(b"\n") else newline) + newline.join(missing) + newline)
            if profile.read_bytes() != raw:
                raise ValueError(f"Profile changed during installation in {profile}")
            staged.replace(profile)


def install(root):
    root = Path(root).resolve()
    selected = list(profiles(root, {"alpha-weather"}))
    folder = root / "modloader" / EDITION
    target = folder / NAME
    data = TABLE.read_bytes()
    if hashlib.sha256(data).hexdigest() != SHA:
        raise ValueError("Unexpected Filip454 table. Check gta-2k-timecycles/README.md")
    if not (folder / "E3 Demo Mission/files/data/main.scm").is_file():
        raise ValueError("Select a collection with the E3 demo installed")
    files = {"files/data/timecyc.dat": data, "mod.xml": MANIFEST.encode(),
             "Credits.txt": b"Filip454, TIMECYCbeta_Filip454.rar. Exact E3 build origin unconfirmed.\n"}
    with TemporaryDirectory(dir=folder.parent) as temp:
        if target.exists():
            if any((target / name).read_bytes() != content for name, content in files.items() if name != "mod.xml"):
                raise ValueError(f"Existing weather files differ in {target}")
            manifest = target / "mod.xml"
            if manifest.read_bytes() == OLD.encode():
                staged = Path(temp) / "mod.xml"
                staged.write_bytes(MANIFEST.encode())
                staged.replace(manifest)
            elif manifest.read_bytes() != MANIFEST.encode():
                raise ValueError(f"Edited weather manifest in {target}")
        else:
            stage = Path(temp) / NAME
            (stage / "files/data").mkdir(parents=True)
            for name, content in files.items():
                (stage / name).write_bytes(content)
            stage.rename(target)
    for profile in selected:
        enable(profile, [ID])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
