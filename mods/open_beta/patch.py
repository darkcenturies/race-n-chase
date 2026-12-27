"""Build a Windows updater patch from two complete Open Beta player ZIPs."""

import argparse
from hashlib import file_digest, sha256
import json
from pathlib import Path
import re
import shutil
import stat
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from tools.collection.build import check_player_hold, scan_defender
from tools.open_beta.verify import digest, require


INVENTORY = "engine/manifest.json"
# Player settings can differ from release bytes. Shortcuts can be rewritten by
# Windows. Ship clean templates so the installer can validate before migrating.
TEMPLATES = {"race-n-chase.ini", "modloader/Vehicle Dynamics/VehicleDynamics.ini"}
REQUIRED = {"re3.exe", "race-n-chase.ini", "engine/layout.gz", "engine/recipes.gz",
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


def _version(label):
    base, _, revision = label.partition("-R")
    require(re.fullmatch(r"(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){1,3}", base)
            and (base == label or re.fullmatch(r"[1-9][0-9]{0,5}", revision)),
            "Use two to four numeric components and an optional -R revision")
    parts = tuple(map(int, base.split(".")))
    return parts + (0,) * (4 - len(parts)) + (int(revision or "1"),)


def build(previous, target, output, from_version, to_version, notes=None):
    require(_version(from_version) < _version(to_version), "Patch versions must increase")
    if notes is not None:
        require(notes.strip() == notes and notes.isprintable() and 0 < len(notes.encode("utf-16le")) <= 120,
                "Supply a one-line patch summary of up to 60 characters")
    filename = f"Patch-Race-n-Chase-{from_version}-{to_version}.zip"
    output.mkdir(parents=True, exist_ok=True)
    result = output / filename
    require(not result.exists(), "Use a fresh output path")
    with ZipFile(previous) as archive:
        old, source_hash = _validate(archive)
    with TemporaryDirectory(dir=output) as temp:
        staged = Path(temp) / filename
        with ZipFile(target) as archive:
            new, target_hash = _validate(archive)
            changed = {k for k in new if old.get(k) != new[k]}
            removed = old.keys() - new.keys()
            require(changed or removed, "The release payload is unchanged")
            names = changed | {k for k in new if k in TEMPLATES or k.lower().endswith(".lnk")}
            expected = {k: new[k] for k in names}
            expected[INVENTORY] = target_hash
            with ZipFile(staged, "x") as patch:
                for name in sorted(expected):
                    info = ZipInfo(name)
                    info.compress_type = ZIP_DEFLATED
                    info.file_size = archive.getinfo(name).file_size
                    with archive.open(name) as src, patch.open(info, "w") as dst:
                        shutil.copyfileobj(src, dst, 1 << 20)
        with ZipFile(staged) as patch:
            require(patch.namelist() == sorted(expected), "Incorrect patch contents")
            _check_bytes(patch, expected)
        patch_hash = digest(staged)
        scan_defender(staged)
        require(digest(staged) == patch_hash, "Patch changed during Defender scan")
        # Publish only a complete, verified file, without replacing an earlier candidate.
        result.hardlink_to(staged)
    print(f"{len(changed)} changed or new, {len(removed)} retired, {result.stat().st_size} bytes")
    print("Patch SHA-256:", patch_hash)
    print(f"{filename}: {source_hash} {target_hash}")
    if notes:
        print("Patch notes:", notes)
    return result


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for arg in ("previous", "target", "output"):
        cli.add_argument(arg, type=Path)
    cli.add_argument("--from-version", required=True)
    cli.add_argument("--to-version", required=True)
    cli.add_argument("--notes")
    build(**vars(cli.parse_args()))
