"""Build a three-shortcut Windows candidate from a verified Open Beta 1.0 pair."""
import argparse
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

from tools.open_beta.shortcuts import ICON, LINKS, SETUP, create_links
from tools.collection.build import verify_re3_release
from tools.open_beta.verify import HERE, HOST, ICON_SOURCE, PRESET, digest, verify_zip


def candidate_preset(original):
    # Keep both legacy profile sections and the KnownFolders registration.
    key = b"loose-vehicle-feb628078d9fbd6a89db\r\n"
    before, included = original.split(b"[Profiles.Beta.IncludeMods]", 1)
    mods, after = included.split(b"[Profiles.Beta.Priority]", 1)
    if mods.splitlines(keepends=True).count(key) != 1:
        raise ValueError("Unexpected Beta Menu Colours registration")
    return (before + b"[Profiles.Beta.IncludeMods]" + mods.replace(key, b"")
            + b"[Profiles.Beta.Priority]" + after)


def assemble(pair, output, *, repack=False, check_only=False):
    if output.suffix.lower() != ".zip" or output.exists():
        raise ValueError("Choose a new ZIP path")
    checksum = output.with_suffix(".zip.sha256")
    if checksum.exists():
        raise FileExistsError(checksum)
    verify_zip(pair, repack)
    if shutil.disk_usage(output.parent).free < 100_000_000_000 + 2 * pair.stat().st_size:
        raise OSError("Insufficient space to keep 100 GB free")
    lock = json.loads((HERE / "source-lock.json").read_text())
    with TemporaryDirectory(dir=output.parent) as temp, ZipFile(pair) as source:
        work = Path(temp)
        host = work / "gta3.exe"
        with source.open(HOST) as stream, host.open("xb") as target:
            shutil.copyfileobj(stream, target)
        verify_re3_release(host, lock["host"])
        links = create_links(output.anchor)
        if check_only:
            return
        staged = work / output.name
        with ZipFile(staged, "x", ZIP_DEFLATED, compresslevel=6) as archive:
            for info in source.infolist():
                name = info.filename
                if name in LINKS or name == "Read Me.txt":
                    continue
                if name == PRESET:
                    archive.writestr(name, candidate_preset(source.read(name)))
                    continue
                with source.open(info) as inp, archive.open(name, "w") as out:
                    shutil.copyfileobj(inp, out, length=1024 * 1024)
            archive.write(ICON_SOURCE, ICON)
            archive.write(HERE / SETUP, SETUP)
            archive.write(HERE / "Read Me.txt", "Read Me.txt")
            for name, contents in links.items():
                archive.writestr(name, contents)
        verify_zip(staged, candidate=True)
        sha = digest(staged)
        staged.rename(output)
        with checksum.open("x", encoding="ascii") as f:
            f.write(f"{sha}  {output.name}\n")
        print(sha, output.name)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("pair", type=Path)
    cli.add_argument("output", type=Path)
    cli.add_argument("--repack", action="store_true", help="Accept regenerated pair shortcut metadata")
    cli.add_argument("--check-only", action="store_true")
    args = cli.parse_args()
    assemble(args.pair.resolve(), args.output.resolve(), repack=args.repack, check_only=args.check_only)
