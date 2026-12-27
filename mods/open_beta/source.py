"""Inputs for private standalone builds. Never fall back to a precompiled player."""
import argparse
import json
import os
from pathlib import Path
import subprocess

from tools.open_beta.beta_details import magazine_title
from tools.open_beta.build import check_player_hold, verify_re3_release
from tools.open_beta.verify import HERE, HOST, PRESET, digest, require
from .plugins import PAYLOADS

ROOT = Path(__file__).resolve().parents[2]
PLUGINS = ("re3.modules", "std.data", "std.fx", "std.movies", "std.scm", "std.sprites",
           "std.stream", "std.text")


def binaries(work):
    engine = work / "engine/src/Release"
    loader = work / "modloader/bin/Release"
    return {
        HOST: engine / "re3.exe",
        **{name: engine / Path(name).name for name in PAYLOADS},
        "runtime/re3/modloader.asi": loader / "modloader.asi",
        **{"runtime/re3/modloader/.data/plugins/gta3/" + name + ".dll": loader / (name + ".dll")
           for name in PLUGINS},
    }


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def revision():
    require(not git("status", "--porcelain"), "Build from a clean checkout")
    commit = git("rev-parse", "HEAD")
    require(commit == git("rev-parse", "origin/main"), "Use fetched main")
    return commit


def check_target(work, target):
    """Reject missing, stale or mixed source trees before packaging."""
    require(target in ("player", "qa"), "Unknown build target")
    tree = work / "source"
    receipt = json.loads((tree / "Port Sources.json").read_bytes())
    require(receipt.get("target") == target and receipt.get("integrated_beta") is True,
            "Wrong source target. Prepare a fresh work directory")
    src = tree / "engine/src"
    qa = target == "qa"
    for name in ("BetaVerification.inc", "VerifySlots.inc"):
        require((src / "core" / name).is_file() == qa, "Unexpected test controller " + name)
    cache = (work / "CMakeCache.txt").read_text(encoding="utf-8").splitlines()
    require(("RNC_QA:BOOL=" + ("ON" if qa else "OFF")) in cache and
            all(k + ":BOOL=ON" in cache for k in ("RNC_BUILD_MODS", "RNC_WITH_LAUNCHER", "RNC_BUILD_MODLOADER")),
            "Unexpected QA compile settings")


def record(work, commit, *, target="player"):
    """Call only after both Release targets have finished in a fresh work directory."""
    check_target(work, target)
    require(revision() == commit, "Source revision changed during compilation")
    files = binaries(work)
    hashes = {name: digest(path) for name, path in files.items()}
    verify_re3_release(files[HOST], hashes[HOST])
    with (work / "compiled.json").open("x", encoding="utf-8") as f:
        json.dump({"source": commit, "target": target, "files": hashes,
                   "symbols": digest(files[HOST].with_suffix(".pdb"))}, f, indent=2, sort_keys=True)


def inputs(work, pair, *, target="player"):
    lock = json.loads((HERE / "source-lock.json").read_bytes())
    require(digest(pair) == lock["archive"], "Expected the locked 1.0 asset archive")
    recorded = json.loads((work / "compiled.json").read_bytes())
    expected = recorded["files"]
    check_player_hold(expected[HOST])
    require(recorded.get("target") == target, "Compiled target mismatch")
    check_target(work, target)
    commit = revision()
    # Packaging-only changes do not require another engine build.
    previous = recorded["source"]
    require(len(previous) == 40 and all(c in "0123456789abcdef" for c in previous),
            "Invalid build revision")
    if previous != commit:
        subprocess.run(["git", "merge-base", "--is-ancestor", previous, commit], cwd=ROOT, check=True)
        require(not git("diff", "--name-only", previous, commit, "--", "src", "tools",
                        "mods", "dependencies", "CMakeLists.txt"),
                "Engine inputs changed. Rebuild from the current revision")
    files = binaries(work)
    require(expected == {name: digest(path) for name, path in files.items()}, "Compiled outputs changed")
    require(recorded.get("symbols") == digest(files[HOST].with_suffix(".pdb")), "Player symbols changed")
    require(expected[HOST] != lock["host"], "The legacy player is not a source build")
    verify_re3_release(files[HOST], expected[HOST])
    files[PRESET] = ROOT / "mods/open_beta" / PRESET
    return files, expected[HOST]


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--work", type=Path, required=True)
    cli.add_argument("--generator")
    cli.add_argument("--qa", action="store_true")
    args = cli.parse_args()
    work = args.work.resolve()
    commit = revision()
    require(not (work / "source").exists() and not (work / "CMakeCache.txt").exists(),
            "Use a fresh build directory for each package")
    flags = ["-G", args.generator] if args.generator else []
    flags += ["-DRNC_WITH_LAUNCHER=ON", "-DRNC_BUILD_MODLOADER=ON", "-DRNC_BUILD_MODS=ON",
              "-DRNC_QA=" + ("ON" if args.qa else "OFF")]
    if args.qa:
        flags.append("-DRNC_QA_ROOT=" + os.environ["RNC_QA_ROOT"])
    art = work / "cache/title.ppm"
    if art.exists():
        title = work / "BetaTitle.inc"
        title.write_text(magazine_title(art), encoding="ascii", newline="\r\n")
        flags.append(f"-DRNC_BETA_TITLE={title}")
    subprocess.run(["cmake", "-S", ROOT, "-B", work, "-A", "x64", *flags], cwd=ROOT, check=True)
    subprocess.run(["cmake", "--build", work, "--config", "Release", "--parallel", "4"],
                   cwd=ROOT, check=True)
    record(work, commit, target="qa" if args.qa else "player")
