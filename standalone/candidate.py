"""Build the private Windows candidate. No release, installer or personal data upload."""
import argparse
import gzip
from xml.etree import ElementTree as ET
from datetime import datetime, timezone
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile
from uuid import uuid4

from .build import check_space
from . import redux
from .source import revision, ROOT
from tools.collection.beta_details import TITLE
from tools.collection.build import scan_defender
from verify import HOST, digest, require

DXVK = "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780"


def cache_pins():
    pins = json.loads((ROOT / "config/dependencies.json").read_bytes())
    names = {name + ".zip": pins[name]["sha256"]
             for name in ("engine", "librw", "modloader", "hez", "rw", "ancestor")}
    names.update({name: pins[name]["sha256"] for name in ("metahost.h", "mscoree.h")})
    names.update({name + ".mp3": pins[name]["sha256"] for name in ("thunder534023", "thunder581125")})
    names.update({"title.ppm": TITLE, "redux.zip": redux.ARCHIVE, "redux-license.txt": redux.LICENSE})
    names.update({key + ".json": value for key, value in redux.DEFINITIONS.items()})
    return names


def stage_cache(source, target):
    target.mkdir(parents=True)
    for name, pin in cache_pins().items():
        path = source / name
        if not path.exists() and name != "title.ppm":
            continue  # The normal pinned fetchers can supply missing dependencies.
        data = path.read_bytes()
        require(sha256(data).hexdigest() == pin, "Unverified cache input " + name)
        (target / name).write_bytes(data)


def resolved_cache(folder):
    pins = cache_pins()
    require({p.name for p in folder.iterdir()} == set(pins), "Unexpected resolved cache contents")
    hashes = {name: digest(folder / name) for name in pins}
    require(hashes == pins, "Resolved dependency differs from its pin")
    return {"cache/" + name: value for name, value in hashes.items()}


def review_path():
    return Path(os.environ["LOCALAPPDATA"]) / "Race-n-Chase/open-beta-review.json"


def require_clearance():
    require(not review_path().exists(), "Open Beta is on hold for local security review")


def package_hashes(archive, updater, checksum):
    """Bind the files tested to the files exported, including both sidecars."""
    manifest = archive.with_suffix(".manifest.json")
    hashes = {manifest.name: digest(manifest)}
    for path in (archive, updater):
        sidecar = path.with_suffix(path.suffix + ".sha256")
        hashes[path.name] = digest(path)
        hashes[sidecar.name] = digest(sidecar)
        require(sidecar.read_text(encoding="ascii").split() == [hashes[path.name], path.name],
                f"Checksum mismatch: {path.name}")
    require(hashes[updater.name] == checksum, "Updater changed after scan")
    return hashes


def record_evidence(public, private, manifest, compiled, packages, inputs):
    """Keep local hash evidence even when verification aborts and scratch is removed."""
    require(compiled["source"] == public and compiled["files"][HOST] == manifest["re3.exe"]
            and compiled["symbols"] == manifest["re3.pdb"], "Compiled player identity mismatch")
    folder = review_path().parent / "build-evidence"
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / (uuid4().hex + ".json")
    with path.open("x", encoding="utf-8") as f:
        json.dump(dict(recorded=datetime.now(timezone.utc).isoformat(),
                       run=os.environ.get("GITHUB_RUN_ID"), attempt=os.environ.get("GITHUB_RUN_ATTEMPT"),
                       framework=public, collection=private, compiled=compiled, files=manifest,
                       packages=packages, inputs=inputs), f, indent=2, sort_keys=True)
    return path


def verify_export(release, extracted, packages, player):
    require(all(digest(release / name) == expected for name, expected in packages.items()),
            "Release files changed before export")
    require(digest(extracted / "re3.exe") == player, "Extracted player changed before export")


def check_runtime_detection(folder, player):
    # A real-time detection can arrive after the clean staging scan. Each build
    # has its own new directory, so no clock or historical signature filter is needed.
    command = """
    $ErrorActionPreference = 'Stop'
    $prefix = $env:RNC_REVIEW_FOLDER
    foreach ($hit in Get-MpThreatDetection) {
        foreach ($resource in $hit.Resources) {
            if ($resource.IndexOf($prefix, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
                Write-Output $hit.ThreatID
            }
        }
    }
    """
    hits = subprocess.check_output(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", command],
        env=dict(os.environ, RNC_REVIEW_FOLDER=str(folder) + os.sep), text=True, timeout=90).split()
    if hits:
        marker = review_path()
        marker.parent.mkdir(parents=True, exist_ok=True)
        with marker.open("x", encoding="utf-8") as f:
            json.dump(dict(player=player, detections=hits), f)
        with (marker.parent / "held-players.txt").open("a", encoding="utf-8") as f:
            f.write("\n" + player + "\n")
        raise ValueError("Defender reported a runtime detection. Candidate held for security review.")


def private_revision(repo):
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=repo, text=True).strip()
    commit = git("rev-parse", "HEAD")
    require(commit == git("rev-parse", "origin/main") and not git("status", "--porcelain"),
            "Supply a clean, fetched Collection main")
    return commit


def collect(config, src, dest):
    # Copy only the allowlisted inputs. The packager verifies their digests.
    names = json.loads((src / "standalone/additions.json").read_bytes())["assets"]
    for name in [*names, "modloader/shared/PixelGFX/PixelGFX.ini"]:
        target = dest / name
        require(target.resolve().is_relative_to(dest), "Invalid asset destination")
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(config["collection"] / name, target)
    data = dest / "shared/GTA III/data"
    data.mkdir(parents=True)
    for name in ("timecyc.dat", "particle.cfg"):
        shutil.copyfile(config["game"] / "data" / name, data / name)


def check_player_export(compiled, manifest, qa_player):
    require(compiled.get("target") == "player", "Only the player target can be exported")
    require(manifest["re3.exe"] == compiled["files"][HOST] and manifest["re3.exe"] != qa_player,
            "QA or mismatched executable in player package")
    for path in manifest:
        name = Path(path).name.lower()
        require(not (name in {"slot-test.enabled", "slot-test.txt", "qa.zip"} or
                     name.startswith(("verify-", "slot-loaded.", "slot-saved.")) or
                     name.endswith((".ilk", ".obj", ".exp", ".map", ".dmp")) or
                     (name.endswith(".pdb") and path != "re3.pdb")),
                "Unexpected developer file " + path)


def candidate(config, output, reserve):
    require_clearance()
    public = revision()
    require(os.environ.get("GITHUB_SHA", public) == public, "Unexpected dispatch revision")
    private = private_revision(config["private"])
    require(digest(config["dxvk"]) == DXVK, "Expected reviewed DXVK 3.1.1 translator")
    scratch = config["scratch"]
    check_space(scratch, reserve)
    require(scratch.drive == output.drive, "Stage and export on the same drive")
    require(not output.exists() and not output.is_relative_to(ROOT), "Use a fresh external output")
    py = [sys.executable, "-B"]
    with tempfile.TemporaryDirectory(prefix="rnc-", dir=scratch) as temp:
        base = Path(temp)
        src, release = base / "src", base / "release"
        subprocess.run([*py, config["private"] / "tools/rnc-packs/compose.py", "harbor", ROOT, src],
                       check=True, cwd=ROOT)
        (src / "standalone/.harbor-effects").write_text(str(config["effects"]), encoding="utf-8")
        collect(config, src, base / "assets")
        inputs = {k: digest(config[k]) for k in ("effects", "pixel", "zip", "header", "dxvk")}
        # compose.py exports the framework index plus the separately verified overlay.
        # Resolve source.py's Git checks against the actual framework checkout.
        git_dir = subprocess.check_output(["git", "rev-parse", "--absolute-git-dir"], cwd=ROOT, text=True).strip()
        env = dict(os.environ, GIT_DIR=git_dir, GIT_WORK_TREE=str(ROOT))

        def run(*args):
            subprocess.run([*py, *args], cwd=src, env=env, check=True)

        tests = ["test_candidate", "test_standalone", "test_portable_saves", "test_save_overwrite", "test_session_recovery",
                 "test_update_engine", "test_updater_preferences", "test_online_updater", "test_setup"]
        subprocess.run([*py, "-m", "unittest", *tests], cwd=ROOT, check=True,
                       env=dict(os.environ, PYTHONPATH=os.pathsep.join(map(str, (ROOT, ROOT / "tests")))))
        subprocess.run(["pwsh.exe", "-NoProfile", "-File", ROOT / "standalone/updater/build.ps1",
                        "-OutputDirectory", release], check=True)
        updater = release / "Race-n-Chase-Updater.exe"
        checksum = digest(updater)
        scan_defender(release)
        require(digest(updater) == checksum, "Updater changed during scan")
        updater.with_suffix(".exe.sha256").write_text(f"{checksum}  {updater.name}\n", encoding="ascii")

        def package(folder, archive, target):
            require_clearance()
            check_space(folder, reserve)
            work = folder / "work"
            stage_cache(config["cache"], work / "cache")
            flags = ["--qa"] if target == "qa" else []
            run("-m", "standalone.source", "--work", work, *flags)
            run("missions.py", "--work", work, "--game", config["game"])
            run("-m", "standalone.build", config["zip"], config["game"], config["header"], folder / "stage",
                archive, "--source-work", work, "--collection", base / "assets", "--pixel-module", config["pixel"],
                "--reserve-gb", str(reserve), *flags)
            dependencies = resolved_cache(work / "cache")
            packages = package_hashes(archive, updater, checksum)
            manifest = json.loads(archive.with_suffix(".manifest.json").read_bytes())
            compiled = json.loads((work / "compiled.json").read_bytes())
            require(compiled.get("target") == target, "Wrong compiled target")
            evidence = record_evidence(public, private, manifest, compiled, packages, {**inputs, **dependencies})
            print("Local build evidence", target, evidence.name, flush=True)
            extracted = folder / "play"
            with ZipFile(archive) as z:
                require(len(z.infolist()) == len(manifest) and set(z.namelist()) == set(manifest),
                        "Archive file list mismatch")
                require(z.testzip() is None, "Archive CRC failure")
                z.extractall(extracted)
            require(all(digest(extracted / k) == v for k, v in manifest.items()), "Extraction mismatch")
            layout = ET.fromstring(gzip.decompress((extracted / "modloader/.data/layout.gz").read_bytes()))
            require(layout.get("target") == target and layout.get("player") == manifest["re3.exe"],
                    "Extracted target mismatch")
            return extracted, packages, manifest, compiled, dependencies

        # No QA file shares a player build directory or enters the export directory.
        with tempfile.TemporaryDirectory(dir=base) as qa_dir:
            qa = Path(qa_dir)
            test_root, _, test_manifest, _, qa_inputs = package(qa, qa / "qa.zip", "qa")
            qa_player = test_manifest["re3.exe"]
            translator = test_root / "renderers/vulkan/d3d9.dll"
            translator.parent.mkdir(parents=True)
            shutil.copyfile(config["dxvk"], translator)
            require(digest(translator) == DXVK, "Verification translator changed")
            for module, report, options in (("verify_startup", "qa-startup.json", ("--dxvk", "--diagnostic")),
                                            ("verify_slots", "qa-slots.json", ())):
                try:
                    run("-m", "standalone." + module, "--root", test_root, "--game", config["game"],
                        *options, "--report", release / report)
                    require(digest(test_root / "re3.exe") == qa_player, "QA player changed during testing")
                finally:
                    check_runtime_detection(qa, qa_player)
                require_clearance()
        archive = release / "Race-n-Chase-Open-Beta-Win64.zip"
        extracted, packages, manifest, compiled, dependencies = package(base, archive, "player")
        require(dependencies == qa_inputs, "Dependencies changed between targets")
        check_player_export(compiled, manifest, qa_player)
        require(revision() == public and private_revision(config["private"]) == private,
                "Source changed during build")
        (release / "compiled.json").write_text(json.dumps(compiled, indent=2), encoding="utf-8")
        (release / "build-info.json").write_text(json.dumps(dict(
            framework=public, collection=private, player_sha256=manifest["re3.exe"],
            qa_player_sha256=qa_player, player_gameplay_verified=False,
            zip_sha256=packages[archive.name], updater_sha256=checksum, distribution="Private review"), indent=2))
        allowed = {archive.name, archive.name+".sha256", archive.with_suffix(".manifest.json").name,
                   updater.name, updater.name+".sha256", "compiled.json", "qa-startup.json", "qa-slots.json",
                   "build-info.json"}
        require({f.name for f in release.iterdir()} == allowed, "Unexpected artifact contents")
        try:
            scan_defender(release)
            verify_export(release, extracted, packages, manifest["re3.exe"])
        finally:
            check_runtime_detection(base, manifest["re3.exe"])
        require_clearance()
        release.rename(output)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--config", type=Path, required=True)
    cli.add_argument("--output", type=Path, required=True)
    cli.add_argument("--reserve-gb", type=int, default=100)
    args = cli.parse_args()
    settings = json.loads(args.config.read_text(encoding="utf-8-sig"))
    candidate({k: Path(v).resolve(strict=True) for k, v in settings.items()},
              args.output.resolve(), args.reserve_gb)
