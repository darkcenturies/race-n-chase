"""Build the private Windows candidate. No release, installer or personal data upload."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile

from .build import check_space
from .source import revision, ROOT
from tools.collection.build import scan_defender
from verify import digest, require

DXVK = "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780"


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


def candidate(config, output, reserve):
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
        src, work, release = base / "src", base / "work", base / "release"
        subprocess.run([*py, config["private"] / "tools/rnc-packs/compose.py", "harbor", ROOT, src],
                       check=True, cwd=ROOT)
        (src / "standalone/.harbor-effects").write_text(str(config["effects"]), encoding="utf-8")
        collect(config, src, base / "assets")
        shutil.copytree(config["cache"], work / "cache")
        # compose.py exports the framework index plus the separately verified overlay.
        # Resolve source.py's Git checks against the actual framework checkout.
        git_dir = subprocess.check_output(["git", "rev-parse", "--absolute-git-dir"], cwd=ROOT, text=True).strip()
        env = dict(os.environ, GIT_DIR=git_dir, GIT_WORK_TREE=str(ROOT))

        def run(*args):
            subprocess.run([*py, *args], cwd=src, env=env, check=True)

        tests = ["test_portable_saves", "test_save_overwrite", "test_session_recovery",
                 "test_update_engine", "test_updater_preferences", "test_online_updater", "test_setup"]
        subprocess.run([*py, "-m", "unittest", *tests], cwd=ROOT, check=True,
                       env=dict(os.environ, PYTHONPATH=os.pathsep.join(map(str, (ROOT, ROOT / "tests")))))
        run("-m", "standalone.source", "--work", work)
        run("missions.py", "--work", work, "--game", config["game"])
        subprocess.run(["powershell.exe", "-NoProfile", "-File", ROOT / "standalone/updater/build.ps1",
                        "-OutputDirectory", release], check=True)
        updater = release / "Race-n-Chase-Updater.exe"
        checksum = digest(updater)
        scan_defender(release)
        require(digest(updater) == checksum, "Updater changed during scan")
        updater.with_suffix(".exe.sha256").write_text(f"{checksum}  {updater.name}\n", encoding="ascii")
        archive = release / "Race-n-Chase-Open-Beta-Win64.zip"
        run("-m", "standalone.build", config["zip"], config["game"], config["header"], base / "stage",
            archive, "--source-work", work, "--collection", base / "assets", "--pixel-module", config["pixel"],
            "--reserve-gb", str(reserve))
        extracted = base / "play"
        with ZipFile(archive) as z:
            require(z.testzip() is None, "Archive CRC failure")
            z.extractall(extracted)
        manifest = json.loads(archive.with_suffix(".manifest.json").read_bytes())
        require(all(digest(extracted / k) == v for k, v in manifest.items()), "Extraction mismatch")
        translator = extracted / "renderers/vulkan/d3d9.dll"
        translator.parent.mkdir(parents=True)
        shutil.copyfile(config["dxvk"], translator)
        require(digest(translator) == DXVK, "Verification translator changed")
        run("-m", "standalone.verify_startup", "--root", extracted, "--game", config["game"],
            "--dxvk", "--diagnostic", "--report", release / "startup.json")
        run("-m", "standalone.verify_slots", "--root", extracted, "--game", config["game"],
            "--report", release / "slots.json")
        require(revision() == public and private_revision(config["private"]) == private,
                "Source changed during build")
        shutil.copyfile(work / "compiled.json", release / "compiled.json")
        (release / "build-info.json").write_text(json.dumps(dict(
            framework=public, collection=private, player_sha256=manifest["re3.exe"],
            zip_sha256=digest(archive), updater_sha256=checksum, distribution="Private review"), indent=2))
        allowed = {archive.name, archive.name+".sha256", archive.with_suffix(".manifest.json").name,
                   updater.name, updater.name+".sha256", "compiled.json", "startup.json", "slots.json",
                   "build-info.json"}
        require({f.name for f in release.iterdir()} == allowed, "Unexpected artifact contents")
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
