"""Verify the locked Open Beta pair without running it or changing a game."""
import argparse
import configparser
import csv
import hashlib
import json
from pathlib import Path
import zipfile

from tools.open_beta.shortcuts import BASE, ICON, LINK_ICON, LINKS, SETUP


ROOT = Path(__file__).resolve().parents[2]
HERE = ROOT / "mods/open_beta/baseline"
HOST = "runtime/re3/gta3.exe"
PRESET = "profiles/Beta.ini"
# Locked pair with only the Menu Colours entry removed from IncludeMods.
CANDIDATE_PRESET_SHA = "5b223c2f6772d3ed2a97553f6673d20e80ef1644771ea6c87603ce0c9f4e7951"
ICON_SOURCE = ROOT / "src/platform/race-n-chase.ico"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require(value, message):
    if not value:
        raise ValueError(message)


def verify_link(name, data, *, candidate=True):
    # WScript emits a Unicode link with an ID list, relative path and arguments.
    # Require the exact StringData fields, including --stock on the clean link.
    require(len(data) >= 82 and data[:4] == b"L\0\0\0" and
            int.from_bytes(data[20:24], "little") == (0xE9 if candidate else 0xA9), name)
    offset = 78 + int.from_bytes(data[76:78], "little")
    fields = [".\\" + HOST.replace("/", "\\"), LINKS[name]]
    if candidate:
        fields.append(LINK_ICON)
    for value in fields:
        encoded = value.encode("utf-16le")
        field = (len(encoded) // 2).to_bytes(2, "little") + encoded
        require(data.startswith(field, offset), name)
        offset += len(field)
    require(data[offset:] == bytes(4), name)


def verify_zip(path, repack=False, *, candidate=False):
    lock = json.loads((HERE / "source-lock.json").read_text())
    manifest = HERE / "manifest.json"
    require(digest(manifest) == lock["manifest"], "Invalid manifest")
    hashes = json.loads(manifest.read_text(encoding="utf-8"))
    groups = json.loads((HERE / "components.json").read_text(encoding="utf-8"))
    with (HERE / "switches.csv").open(encoding="utf-8-sig", newline="") as stream:
        switches = list(csv.DictReader(stream))
    require(len(switches) == len(groups) == 36 and set(groups) == {row["Menu"] for row in switches},
            "Component owners differ from the menu")
    folders = [folder for group in groups.values() for folder in group]
    require(all(groups.values()) and len(folders) == len(set(folders)) == 133,
            "Missing or duplicate component owner")
    # Native features such as Beta HUD have a directory and an XML
    # registration. They need no replacement files under the directory.
    listed = set(lock["directories"])
    for folder in folders:
        prefix = folder + "/"
        require(prefix.startswith("modloader/") and
                (prefix in listed or any(path.startswith(prefix) for path in hashes)),
                f"Missing mod folder {folder}")
    for member in hashes:
        if member.startswith("modloader/") and not member.endswith("/collection-pack.xml"):
            require(sum(member.startswith(folder + "/") for folder in folders) == 1,
                    f"Missing or ambiguous mod owner for {member}")
    require(hashes[HOST] == lock["host"], "Host mismatch")
    if candidate:
        hashes[BASE] = None
        hashes[ICON] = digest(ICON_SOURCE)
        hashes[SETUP] = digest(HERE / SETUP)
        hashes[PRESET] = CANDIDATE_PRESET_SHA
        hashes["Read Me.txt"] = digest(HERE / "Read Me.txt")
    elif not repack:
        require(digest(path) == lock["archive"], "This ZIP differs from the tested build")
    with zipfile.ZipFile(path) as archive:
        files = [i for i in archive.infolist() if not i.is_dir()]
        directories = sorted(i.filename for i in archive.infolist() if i.is_dir())
        require(directories == lock["directories"], "Directory list changed")
        require(len(files) == len(hashes) and set(i.filename for i in files) == hashes.keys(),
                "Missing, duplicate or unapproved files")
        for info in files:
            name = info.filename
            if (candidate or repack) and name in LINKS:
                data = archive.read(info)
                verify_link(name, data, candidate=candidate)
                continue
            with archive.open(info) as stream:
                require(hashlib.file_digest(stream, "sha256").hexdigest() == hashes[name], name)
    print(f"{len(hashes)} archive files verified")


def check_player_and_effects(folder, report, require):
    # The paired QA runs exercise the normal outfit, including both previews.
    claude = (folder / "claude-smoke.txt").read_text().splitlines()
    normal = "vertices=1279 head=220 materials=19 textureMask=7 PASS"
    alex = "vertices=1936 head=298 materials=16 textureMask=16 PASS"
    require(report.count("Claude default and Alex selection PASS") == 1 and claude == [
        'saved=$$"" e3-player=1 model=player Alex selectable=1',
        "preview " + normal,
        "Alex preview " + alex,
        "playerp " + normal,
        "playerx vertices=1204 head=168 materials=20 textureMask=15 PASS",
        "default " + normal,
        "Alex " + alex,
        "default " + normal,
        'restored=$$"" PASS',
    ], f"{folder.name} Claude or Alex selection, geometry or restoration changed")
    checks = [line.split() for line in report if " initial=" in line]
    for effect in ("e3-ambient-occlusion", "e3-colour-filter"):
        # The host compares draw counters on both the changed and restored frames.
        rendered = [field for row in checks if row[0] == effect
                    for field in row if field.startswith("rendered=")]
        require(rendered == ["rendered=1"], f"{folder.name} missing render proof for {effect}")
    return checks


def check_city_defaults(folder, checks, require):
    expected = {"pack-beta-city": 1, "e3-weather": 1, "beta-no-light-streaks": 0,
                "e3-light-glows": 1, "extended-manual-reload": 1, "beta-blips": 1,
                "e3-ambient-occlusion": 1, "e3-colour-filter": 1}
    observed = {row[0]: row for row in checks}
    for key, enabled in expected.items():
        require(f"initial={enabled}" in observed.get(key, []), f"{folder.name} wrong default for {key}")
    city = observed["pack-beta-city"]
    for metric in ("streams", "instances", "col"):
        counts = [int(field.split("=")[1]) for field in city if field.startswith(metric + "=")]
        require(len(counts) == 1 and counts[0] > 0, f"{folder.name} missing city {metric} evidence")


def refresh_enabled(text):
    # The loader rewrites the installed INI with spaces around the equals sign.
    config = configparser.ConfigParser(interpolation=None, delimiters=("=",))
    config.read_string(text)
    return config.get("Config", "AutoRefresh", fallback="").casefold() == "true"


def check_session(root, *, candidate=False):
    mounts = json.loads((HERE / "mounts.json").read_text(encoding="utf-8"))
    with (HERE / "switches.csv").open(newline="", encoding="utf-8") as file:
        switches = list(csv.DictReader(file))
    manifest = json.loads((HERE / "manifest.json").read_text(encoding="utf-8"))
    if candidate:
        manifest[PRESET] = CANDIDATE_PRESET_SHA
    for name in (HOST, PRESET):
        require(digest(root / name) == manifest[name], name)
    for edition, expected in mounts.items():
        folder = root / ".cache/Beta" / edition
        settings = (folder / "modloader/.data/config.ini").read_text(encoding="utf-8-sig")
        require(refresh_enabled(settings), f"{edition} requires AutoRefresh")
        for relative, hexdigest in expected.items():
            file = folder / relative
            require((digest(file) if file.is_file() else None) == hexdigest, f"{edition} {relative}")
        report = (folder / "live-smoke.txt").read_text().splitlines()
        require(report[-1] == "PASS", edition)
        states = {row["Id"]: row[edition] for row in switches if row[edition]}
        checks = check_player_and_effects(folder, report, require)
        check_city_defaults(folder, checks, require)
        require(all("toggled=1" in r and "restored=1" in r and r[-1] == "PASS" for r in checks),
                "A menu switch failed to change or restore")
        observed = {r[0]: ("New Game" if "NEW_GAME" in r else "Live") for r in checks}
        require(len(checks) == len(states) and observed == states, "Switch result changed")
        result = (folder / "verify-result.txt").read_text()
        require("capture=1" in result and "settings_match=1" in result and
                float(result.split("distance=")[1].split()[0]) > 0.5, "Movement or capture failed")
        print(f"{edition} verified {len(expected)} paths and {len(states)} menu entries")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--session", type=Path, help="Also check this isolated, exercised QA extraction")
    parser.add_argument("--repack", action="store_true", help="Allow changed ZIP timestamps and shortcut metadata")
    parser.add_argument("--candidate", action="store_true", help="Check all three Race'n'Chase links and payload")
    args = parser.parse_args()
    verify_zip(args.archive, args.repack, candidate=args.candidate)
    if args.session:
        check_session(args.session, candidate=args.candidate)
