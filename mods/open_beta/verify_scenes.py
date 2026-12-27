"""Check isolated Story runs for real skip behavior and the return to gameplay."""

import argparse
import csv
from pathlib import Path


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def fields(line):
    return dict(word.split("=", 1) for word in line.split() if "=" in word)


def session(folder, enabled=True):
    lines = (folder / "verify-result.txt").read_text().splitlines()
    result = fields(" ".join(lines))
    require(result["story"] == "1" and result["delivery"] == "0" and
            result["capture"] == result["settings_match"] == "1" and
            float(result["distance"]) > 0.5, f"Story gameplay failed in {folder}")
    selected = "beta-scene-skip" in result["active"].split("|")
    require(selected == enabled, f"Unexpected Scene Skip selection in {folder}")
    return result["pid"]


def verify(early, disabled, late, transition):
    seen = set()
    for folder, enabled, key in [(early, True, "first-space"), (disabled, False, "first-space"),
                                 (late, True, "cross")]:
        pid = session(folder, enabled)
        require(pid not in seen, "Repeated renderer process")
        seen.add(pid)
        report = fields((folder / "scene-smoke.txt").read_text())
        require(report["input"] == key and report["control"] == "1" and
                report["accelerated"] == str(int(enabled)), f"Wrong skip result in {folder}")
        if enabled:
            require(report["wide"] == "0", f"Camera still locked in {folder}")
        if key == "first-space":
            with (folder / "scene-cross.csv").open(newline="") as f:
                row, = csv.DictReader(f)
            require(row["pid"] == pid and row["skipped"] == "1" and 4 <= int(row["ticks"]) < 90,
                    f"Single early native press missed in {folder}")
    pid = session(transition)
    require(pid not in seen, "Expected a separate unskipped recording")
    with (transition / "scene-frames.csv").open(newline="") as f:
        rows = list(csv.DictReader(f))
    require(rows and all(r["pid"] == pid and int(r["index"]) == i for i, r in enumerate(rows)),
            "Missing or mixed scene samples")
    require(any(r["cutscene"] == "1" and r["fade"] == "0" for r in rows),
            "No visible native cutscene")
    for a, b in zip(rows, rows[1:]):
        if (a["wide"], a["controls"], b["wide"], b["controls"]) == ("1", "0", "0", "1"):
            require(a["fade"] == b["fade"] == "0", "Handoff hidden behind a fade")
            return int(a["index"]), int(b["index"])
    raise ValueError("Missing scripted camera handoff")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("early", "disabled", "late", "transition"):
        cli.add_argument(name, type=Path)
    print("Inspect the last scripted frame and first playable frame", verify(**vars(cli.parse_args())))
