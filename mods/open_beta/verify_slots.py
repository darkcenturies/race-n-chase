"""Test real Story slots in a new disposable extraction on the isolated desktop."""
import argparse
import gzip
import json
import os
from pathlib import Path
import re
from xml.etree import ElementTree

from .build import scan_staging
from .verify_startup import _isolated
from tools.collection.build import check_player_hold
from tools.open_beta.verify import digest, require


def verify(root, game, report, points=(1, 2, 3)):
    player = root / "re3.exe"
    layout = ElementTree.fromstring(gzip.decompress((root / "engine/layout.gz").read_bytes()))
    require(layout.get("target") == "qa", "Run automation only on a disposable QA package")
    expected = layout.attrib["player"]
    scan_staging(root, expected)
    cache = root / ".test/.cache/Beta/Story"
    saves = root / "userfiles/story"
    require(not list(saves.glob("GTA3sf*")), "Only use a disposable extraction with empty Story slots")
    marker = root / "slot-test.enabled"
    marker.touch(exist_ok=False)
    results = []
    try:
        for slot in points:
            path = saves / f"GTA3sf{slot}.b"
            row = {"slot": slot}
            for load in (False, True):
                phase = "loaded" if load else "saved"
                env = dict(os.environ, ALSOFT_DRIVERS="null", RNC_VERIFY_DXVK="1",
                           RNC_SLOT_TEST=str(slot), RNC_SLOT_LOAD=str(int(load)),
                           BETA_LIVE_CHECK="0", RNC_VERIFY_SCROLL="0")
                check_player_hold(expected)
                require(digest(player) == expected, "Player changed")
                evidence = cache / "slot-test.txt"
                evidence.unlink(missing_ok=True)
                window = _isolated(root, [str(player), "--story", "--test", str(game), "verify"], env)
                lines = evidence.read_text(encoding="latin1").splitlines()
                last = next(s for s in lines if s.startswith(phase + " "))
                state = dict(re.findall(r"(\w+)=([^\s]+)", last.split(" path=")[0]))
                require(state["pid"] == str(window.pid) and state["mission"] == "0" and
                        state["last"] == f"LM{slot}" and int(state["passed"]) >= slot, last)
                sidecar = path.with_suffix(".b.darkel")
                require(path.stat().st_size > 0 and sidecar.stat().st_size > 0, "Incomplete slot")
                row[phase] = dict(state, sha256=digest(path), size=path.stat().st_size,
                                  darkel=digest(sidecar))
                print(slot, phase, row[phase], flush=True)
            require(row["loaded"]["pid"] != row["saved"]["pid"], "No restart")
            for key in ("cash", "passed", "last", "sha256", "size", "darkel"):
                require(row["loaded"][key] == row["saved"][key], f"Slot {slot} changed {key}")
            results.append(row)
            report.write_text(json.dumps({"player":expected,"story":results}, indent=2))
    finally:
        marker.unlink(missing_ok=True)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("root", "game", "report"):
        cli.add_argument("--"+name, type=Path, required=True)
    args = cli.parse_args()
    verify(args.root.resolve(strict=True), args.game.resolve(strict=True), args.report)
