"""Build a cumulative Windows update or a legacy patch from complete Open Beta ZIPs."""

import argparse
from hashlib import file_digest, sha256
import json
from pathlib import Path
import re
import shutil
import stat
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from tools.open_beta.build import check_player_hold, scan_defender
from tools.open_beta.verify import digest, require


INVENTORY = "engine/manifest.json"
# Include mutable settings only when the target ships them. Historical targets
# used a separate vehicle INI. A newer target must never recreate that folder.
TEMPLATES = {"race-n-chase.ini", "modloader/Vehicle Dynamics/VehicleDynamics.ini"}
PLAYERS = {"re3.exe", "rnc.exe"}
REQUIRED = {"race-n-chase.ini", "engine/layout.gz", "engine/recipes.gz",
            "modloader.asi", "OpenAL32.dll", "libmpg123-0.dll", "engine/Flac.dll",
            "engine/Beta-defaults.ini", "GTA III Beta.lnk"}
DEVICE = re.compile(r"(?:CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|(?:COM|LPT)[1-9¹²³]) *(?:\.|$)", re.I)


def _inventory(pairs):
    files = {}
    seen = set()
    for key, value in pairs:
        require(key.casefold() not in seen, "Duplicate inventory key " + key)
        require(isinstance(value, str) and re.fullmatch(r"[a-fA-F0-9]{64}", value),
                "Invalid SHA-256 for " + key)
        files[key] = value.lower()
        seen.add(key.casefold())
    return files


def _validate(archive):
    seen = set()
    total = 0
    require(len(archive.infolist()) <= 50000, "Too many files")
    for entry in archive.infolist():
        name = entry.filename
        key = name.casefold()
        total += entry.file_size
        require(entry.file_size <= 2 << 30 and total <= 16 << 30, "Package too large")
        require(name == entry.orig_filename and len(name) < 240 and
                not re.search(r'[\\:*?"<>|~\x00-\x1f]', name) and
                all(p and p == p.strip() and not p.endswith(".") and not DEVICE.match(p)
                    for p in name.split("/")), "Unsafe package path " + name)
        require(not stat.S_ISLNK(entry.external_attr >> 16) and not entry.external_attr & 0x400,
                "Linked file " + name)
        require(key not in seen, "Duplicate package file " + name)
        seen.add(key)
    require(INVENTORY in archive.namelist() and archive.getinfo(INVENTORY).file_size <= 16 << 20,
            "Missing or oversized embedded inventory")
    raw = archive.read(INVENTORY)
    files = json.loads(raw.decode("utf-8"), object_pairs_hook=_inventory)
    require(isinstance(files, dict) and REQUIRED <= files.keys() and INVENTORY not in files
            and len(PLAYERS.intersection(files)) == 1
            and files.keys() | {INVENTORY} == set(archive.namelist()),
            "Expected a complete player ZIP matching its inventory")
    for name, value in files.items():
        if name.lower().endswith((".exe", ".dll", ".asi", ".cleo", ".val")):
            check_player_hold(value)
    _check_bytes(archive, files)
    return files, sha256(raw).hexdigest()


def _check_bytes(archive, expected):
    for name, value in expected.items():
        with archive.open(name) as stream:
            require(file_digest(stream, "sha256").hexdigest() == value, "Incorrect digest for " + name)


VERSION = re.compile(r"((?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){1,3})"
                     r"(?:-(RC|R)([1-9][0-9]{0,5}))?")


def _version(label):
    match = VERSION.fullmatch(label)
    require(match, "Use two to four numeric components and an optional -RC or -R number")
    base, stage, number = match.groups()
    parts = tuple(map(int, base.split(".")))
    # Candidates precede the final release, whose first revision is implicit.
    return parts + (0,) * (4 - len(parts)) + (stage != "RC", int(number or "1"))


def _check_notes(notes):
    if notes is not None:
        require(notes.strip() == notes and notes.isprintable() and 0 < len(notes.encode("utf-16le")) <= 120,
                "Supply a one-line patch summary of up to 60 characters")


def _write(archive, output, filename, entries, documents):
    """Stream target files once. Verify both the payload and the generated text."""
    output.mkdir(parents=True, exist_ok=True)
    result = output / filename
    require(not result.exists(), "Use a fresh output path")
    expected = {key: value for key, (_, value) in entries.items()}
    expected.update({key: sha256(value).hexdigest() for key, value in documents.items()})
    require(len(expected) <= 50000, "Too many update files")
    with TemporaryDirectory(dir=output) as temp:
        staged = Path(temp) / filename
        with ZipFile(staged, "x") as patch:
            for name in sorted(expected):
                info = ZipInfo(name)
                info.compress_type = ZIP_DEFLATED
                if name in documents:
                    patch.writestr(info, documents[name])
                    continue
                source, _ = entries[name]
                info.file_size = archive.getinfo(source).file_size
                with archive.open(source) as src, patch.open(info, "w") as dst:
                    shutil.copyfileobj(src, dst, 1 << 20)
        with ZipFile(staged) as patch:
            require(patch.namelist() == sorted(expected), "Incorrect patch contents")
            _check_bytes(patch, expected)
        patch_hash = digest(staged)
        scan_defender(staged)
        require(digest(staged) == patch_hash, "Patch changed during Defender scan")
        # Publish only a complete, verified file, without replacing an earlier candidate.
        result.hardlink_to(staged)
    print("Patch SHA-256:", patch_hash)
    return result


def build(previous, target, output, from_version, to_version, notes=None):
    require(_version(from_version) < _version(to_version), "Patch versions must increase")
    _check_notes(notes)
    filename = f"Patch-Race-n-Chase-{from_version}-{to_version}.zip"
    with ZipFile(previous) as archive:
        old, source_hash = _validate(archive)
    with ZipFile(target) as archive:
        new, target_hash = _validate(archive)
        changed = {k for k in new if old.get(k) != new[k]}
        removed = old.keys() - new.keys()
        require(changed or removed, "The release payload is unchanged")
        names = changed | {k for k in new if k in TEMPLATES or k.lower().endswith(".lnk")}
        entries = {k: (k, new[k]) for k in names}
        entries[INVENTORY] = (INVENTORY, target_hash)
        result = _write(archive, output, filename, entries, {})
    print(f"{len(changed)} changed or new, {len(removed)} retired, {result.stat().st_size} bytes")
    print(f"{filename}: {source_hash} {target_hash}")
    if notes:
        print("Patch notes:", notes)
    return result


def _manual_paths(files):
    """Only stock package paths may be copied or listed for manual removal."""
    roots = REQUIRED | PLAYERS | {"Demo.lnk", "GTA III Beta Demo.lnk", "Race'n'Chase.lnk", "Read Me.txt",
                        "credits.txt", "re3.pdb", "cleo_redux64.asi", "bass64.dll"}
    paths = {INVENTORY: INVENTORY}
    folders = {"engine"}
    for path in files:
        key = path.casefold()
        nested = path.startswith(("modloader/", "engine/", "cleo/"))
        require(path.isprintable() and (path in roots or
                (nested and not key.endswith((".exe", ".lnk", ".cmd", ".bat", ".ps1", ".hpm")))),
                "Unexpected manual update path " + path)
        paths[key] = path
        folders.update(key[:i] for i, char in enumerate(key) if char == "/")
    require(not folders.intersection(paths), "File and directory collision in package")
    return paths, folders


def _instructions(sources, version, move_aside):
    labels = "\n".join(f"{label}  {value}" for label, value in sources.items())
    settings = "\n".join(f"{label}\n" + ("\n".join("  " + name for name in paths) or "  None")
                         for label, paths in move_aside.items())
    return f"""Race'n'Chase Open Beta {version} manual update

1. Close the game. Extract the update to a separate folder.
2. Find your installed version in Read Me.txt in the game folder. If unsure,
   open PowerShell in your game folder and run Get-FileHash engine/manifest.json
   Compare the SHA-256 value with the list below. If none matches, use the
   full ZIP in a new folder. Back up any bundled files you edited yourself.
3. Check the list below for your installed version. Move any listed settings
   and shortcuts outside your game folder so retired mods stay inactive.
   Keep any custom files. Skip missing files.
4. Open only Remove-<your installed version>.txt from this update. Delete
   only those old game files, relative to your game folder.
   Skip missing files. An empty list means nothing needs removing.
   Never delete a whole mod folder, custom files, settings or saves.
5. Copy the contents of Files into your game folder. Merge
   folders and replace matching files. Leave Defaults alone unless you're
   restoring a missing shortcut or settings file. Keep your own edits.

Settings and shortcuts to move outside the game folder, by installed version
{settings}

Supported versions and SHA-256 values for engine/manifest.json
{labels}
""".replace("\n", "\r\n").encode("utf-8")


def build_cumulative(bases, target, output, to_version, notes=None):
    """One direct upgrade from each listed, independently verified release."""
    _check_notes(notes)
    end = _version(to_version)
    require(bases and all(_version(v) < end for v in bases), "Supply earlier base versions")
    require(len({_version(v) for v in bases}) == len(bases), "Duplicate base version")
    filename = f"Update-Race-n-Chase-{to_version}.zip"
    sources, documents, move_aside = {}, {}, {}
    with ZipFile(target) as archive:
        new, target_hash = _validate(archive)
        paths, folders = _manual_paths(new)
        templates = {k.casefold() for k in TEMPLATES}
        defaults = {k for k in new if k.casefold() in templates or k.lower().endswith(".lnk")}
        changed = set()
        for label in sorted(bases, key=_version):
            with ZipFile(bases[label]) as base:
                old, source_hash = _validate(base)
            player = next(iter(PLAYERS.intersection(new)))
            require(old.get(player) == new[player],
                    "The game executable changed. Use Race'n'Chase Updater for an engine update.")
            require(old != new, "The release payload is unchanged for " + label)
            require(source_hash not in sources.values(), "Duplicate base inventory")
            sources[label] = source_hash
            previous, old_folders = _manual_paths(old)
            require(not folders.intersection(previous) and not old_folders.intersection(paths),
                    "File and directory swaps require a clean installation")
            # A case-only rename could make a removal delete the replacement on Windows.
            require(all(paths[k] == previous[k] for k in paths.keys() & previous.keys()),
                    "Case-only path changes require a clean installation")
            changed.update(k for k in new if old.get(k) != new[k])
            retired = old.keys() - new.keys()
            move_aside[label] = sorted(k for k in retired if k.lower().endswith((".ini", ".lnk")))
            remove = sorted(retired.difference(move_aside[label]))
            documents[f"Remove-{label}.txt"] = "".join(k + "\r\n" for k in remove).encode("utf-8")
        documents["Instructions.txt"] = _instructions(sources, to_version, move_aside)
        entries = {"Files/" + k: (k, new[k]) for k in changed - defaults}
        entries["Files/" + INVENTORY] = (INVENTORY, target_hash)
        entries.update({"Defaults/" + k: (k, new[k]) for k in defaults})
        result = _write(archive, output, filename, entries, documents)
    print(f"{len(changed)} changed or new across {len(bases)} releases, {result.stat().st_size} bytes")
    print(f"Manifest SHA-256: {target_hash}")
    for label, source_hash in sources.items():
        print(f"{filename}: {label} {source_hash} {target_hash}")
    if notes:
        print("Patch notes:", notes)
    return result


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("previous", type=Path, nargs="?", help="Legacy single-source patch only")
    cli.add_argument("target", type=Path)
    cli.add_argument("output", type=Path)
    mode = cli.add_mutually_exclusive_group(required=True)
    mode.add_argument("--base", action="append", metavar="VERSION=ZIP", help="Repeat for each supported release")
    mode.add_argument("--from-version", help="Legacy single-source patch only")
    cli.add_argument("--to-version", required=True)
    cli.add_argument("--notes")
    args = cli.parse_args(argv)
    if args.base:
        if args.previous:
            cli.error("Supply all previous ZIPs with --base VERSION=ZIP")
        bases = {}
        for spec in args.base:
            label, _, path = spec.partition("=")
            if not label or not path or label in bases:
                cli.error("Use --base VERSION=ZIP once per version")
            bases[label] = Path(path)
        return build_cumulative(bases, args.target, args.output, args.to_version, args.notes)
    if not args.previous:
        cli.error("--from-version requires a previous ZIP")
    return build(args.previous, args.target, args.output, args.from_version, args.to_version, args.notes)


if __name__ == "__main__":
    main()
