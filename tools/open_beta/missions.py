"""Reproduce the E3 mission and two Story patches without bundling retail scripts."""
import argparse
from hashlib import sha256
import json
from pathlib import Path
import zipfile
from tools.open_beta.beta_jobs import compile_jobs, edits, messages
from tools.open_beta.beta_ambulance import TEXT
from tools.editions.iii_beta_mission import script
from tools.scm_gta3 import schema_text


def archive_files(archive, paths):
    """Read only the script and command definitions from the pinned engine archive."""
    result = {}
    with zipfile.ZipFile(archive) as source:
        for entry in source.infolist():
            name = entry.filename.split("/", 1)[-1]
            if not entry.is_dir() and name in paths:
                result[name] = source.read(entry)
    return result


def generate(engine, retail=None):
    files = archive_files(engine, ("gamefiles/data/main_freeroam.scm", "src/control/ScriptCommands.h",
                                    "src/control/ScriptDebug.cpp"))
    commands = schema_text(files["src/control/ScriptCommands.h"].decode("latin1"),
                           files["src/control/ScriptDebug.cpp"].decode("latin1"))
    yield "GTA III Beta/E3 Demo Mission/files/data/main.scm", script(files["gamefiles/data/main_freeroam.scm"], commands)
    if retail:
        original = (retail / "data/main.scm").read_bytes()
        for key, patches in compile_jobs(original, commands).items():
            folder = "Beta Paramedic" if key == "beta-paramedic" else "Marty Chonks Payphone"
            prefix = f"GTA III Beta Story/{folder}/files/collection-live/{key}"
            yield prefix + "/story.xml", edits(original, patches)
            if key == "beta-paramedic":
                yield prefix + "/dispatch.gxt", messages(TEXT)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--work", type=Path, default=Path("build"))
    cli.add_argument("--game", type=Path)
    args = cli.parse_args()
    root = Path(__file__).resolve().parents[2]
    manifest = json.loads((root / "mods/open_beta/baseline/manifest.json").read_bytes())
    pin = json.loads((root / "dependencies/dependencies.json").read_bytes())["hez"]["sha256"]
    cache = args.work / "cache"
    engine = cache / f"hez-{pin}.zip"
    if not engine.exists():
        engine = cache / "hez.zip"
    if sha256(engine.read_bytes()).hexdigest() != pin:
        raise ValueError("Unexpected engine archive")
    for name, data in generate(engine, args.game):
        if sha256(data).hexdigest() != manifest["modloader/" + name]:
            raise ValueError(f"Open Beta 1.0 mismatch for {name}")
        path = args.work / "modloader" / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        print("Verified", name)
