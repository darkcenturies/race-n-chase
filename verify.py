"""Verify the locked Open Beta pair without running it or changing a game."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import zipfile


HERE = Path(__file__).resolve().parent
HOST = "runtime/re3/re3.exe"


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def require(value, message):
    if not value:
        raise ValueError(message)


def verify_zip(path, repack=False):
    lock = json.loads((HERE / "source-lock.json").read_text())
    manifest = HERE / "manifest.json"
    require(digest(manifest) == lock["manifest"], "Invalid manifest")
    hashes = json.loads(manifest.read_text(encoding="utf-8"))
    require(hashes[HOST] == lock["host"], "Host mismatch")
    if not repack:
        require(digest(path) == lock["archive"], "This ZIP differs from the tested build")
    with zipfile.ZipFile(path) as archive:
        files = [i for i in archive.infolist() if not i.is_dir()]
        directories = sorted(i.filename for i in archive.infolist() if i.is_dir())
        require(directories == lock["directories"], "Directory list changed")
        require(len(files) == len(hashes) and set(i.filename for i in files) == hashes.keys(),
                "Missing, duplicate or unapproved files")
        for info in files:
            name = info.filename
            if repack and name in ("Open Beta - Story.lnk", "Open Beta - Demo.lnk"):
                # Windows records volatile shell-link information. Check both targets.
                data = archive.read(info)
                profile = "GTA III Beta" + (" Story" if "Story" in name else "")
                require(r".\runtime\re3\re3.exe".encode("utf-16le") in data and
                        ('-modprof "' + profile + '"').encode("utf-16le") in data, name)
                continue
            with archive.open(info) as stream:
                require(hashlib.file_digest(stream, "sha256").hexdigest() == hashes[name], name)
    print(f"{len(hashes)} archive files verified")


def check_session(root):
    mounts = json.loads((HERE / "mounts.json").read_text(encoding="utf-8"))
    with (HERE / "switches.csv").open(newline="", encoding="utf-8") as file:
        switches = list(csv.DictReader(file))
    manifest = json.loads((HERE / "manifest.json").read_text(encoding="utf-8"))
    for name in (HOST, "profiles/Beta.ini"):
        require(digest(root / name) == manifest[name], name)
    for edition, expected in mounts.items():
        folder = root / ".cache/Beta" / edition
        require("AutoRefresh=true" in (folder / "modloader/.data/config.ini").read_text(), "AutoRefresh")
        for relative, hexdigest in expected.items():
            file = folder / relative
            require((digest(file) if file.is_file() else None) == hexdigest, f"{edition} {relative}")
        report = (folder / "live-smoke.txt").read_text().splitlines()
        require(report[-1] == "PASS", edition)
        states = {row["Id"]: ("PASS" if row[edition] == "Live" else "RESTART")
                  for row in switches if row[edition]}
        checks = [line.split() for line in report if "restored=1" in line]
        require(len(checks) == len(states) and {r[0]:r[-1] for r in checks} == states, "Switch result changed")
        result = (folder / "verify-result.txt").read_text()
        require("capture=1" in result and "settings_match=1" in result and
                float(result.split("distance=")[1].split()[0]) > 0.5, "Movement or capture failed")
        print(f"{edition} verified {len(expected)} paths and {len(states)} menu entries")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--session", type=Path, help="Also check this isolated, exercised QA extraction")
    parser.add_argument("--repack", action="store_true", help="Allow changed ZIP timestamps and shortcut metadata")
    args = parser.parse_args()
    verify_zip(args.archive, args.repack)
    if args.session:
        check_session(args.session)
