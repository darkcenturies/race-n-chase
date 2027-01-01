"""Stage official Stories runtimes from locally supplied, pinned release ZIPs."""

import argparse
import hashlib
from pathlib import Path
from zipfile import ZipFile


RELEASES = {
    "reLCS": ("v1.0-test4", "0ffc09afc5d0fed2332c652d2b7b452ad35a78300b9fd97019ed5d17d088c521"),
    "reVCS": ("v1.0", "663fa9f385b9379cf20d763b5510c501ca80d0605cca0df4b69ea5b6c676b007"),
}


def stage(name: str, archives: Path, destination: Path) -> None:
    version, digest = RELEASES[name]
    archive = archives / f"{name}-{version}-windows-x86_64.zip"
    with archive.open("rb") as source:
        if hashlib.sha256(source.read()).hexdigest() != digest:
            raise ValueError(f"Unexpected release hash for {archive.name}")
        source.seek(0)
        with ZipFile(source) as bundle:
            folder = destination / "engines" / name[2:].lower()
            for entry in bundle.infolist():
                if entry.is_dir():
                    continue
                relative = Path(entry.filename).relative_to(name)
                if relative != Path(name + ".exe") and relative.parent != Path("licenses"):
                    continue
                path = folder / relative
                data = bundle.read(entry)
                if path.exists():
                    if path.read_bytes() != data:
                        raise FileExistsError(f"Refusing to overwrite {path}")
                    continue
                path.parent.mkdir(parents=True, exist_ok=True)
                with path.open("xb") as target:
                    target.write(data)
            print(f"{name} {version} verified in {folder}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archives", type=Path, help="directory with the official release archives")
    parser.add_argument("destination", type=Path, help="build folder containing reGTA.exe")
    parser.add_argument("--game", choices=RELEASES)
    args = parser.parse_args()
    for game in [args.game] if args.game else RELEASES:
        stage(game, args.archives, args.destination)
