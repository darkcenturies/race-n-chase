"""Exercise the standalone preset on a disposable, isolated test copy.

The caller supplies the approved launcher. It must start --test ... verify,
set BETA_LIVE_CHECK=1, enforce desktop isolation and return
the observed renderer PID after successful exit. Keep the same .test cache.
"""

from pathlib import Path
import time

from tools.open_beta.verify import require


MODES = ("story", "demo")


def _read(folder, name, started):
    path = folder / name
    require(path.stat().st_mtime_ns >= started, f"Stale {path}")
    return path.read_text(encoding="utf-8-sig").splitlines()


def _session(folder, mode, pid, started):
    result = _read(folder, "verify-result.txt", started)
    require(len(result) >= 5 and result[0].startswith(f"pid={pid} ") and "capture=1" in result[0].split() and
            "settings_match=1" in result[1] and float(result[0].split("distance=")[1].split()[0]) > 0.5 and
            result[3].startswith(f"delivery={int(mode == 'demo')} missions={1 if mode == 'demo' else 80} "), f"Wrong renderer or failed gameplay: {mode}")
    require(result[4].startswith("active=|") and result[4].endswith("|"), "Missing active components")
    members = result[4][8:-1].split("|")
    active = set(members)
    require(len(active) == len(members) and "" not in active, "Invalid active component list")
    catalog = _read(folder, "collection-mod-catalog.txt", started)
    states = {}
    for line in catalog:
        if line.startswith("mod\t"):
            _, key, value, _ = line.split("\t")
            require(key not in states and value in ("0", "1"), f"Invalid menu row: {line}")
            states[key] = value == "1"
    expected = 53 + int("vehicle-dynamics" in states)
    require(len(states) == expected, f"Expected {expected} {mode} switches, found {len(states)}")
    return states, active


def _live(folder, pid, started, states, active):
    report = _read(folder, "live-smoke.txt", started)
    require(report and report[0] == f"pid={pid}" and report[-1] == "PASS",
            "Expected an in-process check with no pending switches")
    observed = set()
    for line in report[1:-1]:
        if line in ("frontend sprites=4", "direct startup, staged menu atlas", "Claude default and Alex selection PASS"):
            continue
        key = line.partition(" ")[0]
        require(key in states and key not in observed, f"Unexpected or repeated switch: {key}")
        observed.add(key)
        fields = line.split()
        require(line.startswith(f"{key} initial={int(states[key])} ") and line.endswith(" PASS") and
                "toggled=1" in fields and "restored=1" in fields and
                not any(token.endswith("=0") for token in fields if token.startswith(
                    ("before=", "toggled=", "restored=", "captured=", "rendered="))) and
                not {"RESTART", "NEW_GAME", "FAIL", "SKIP"}.intersection(fields),
                f"Incomplete live check: {line}")
    require(observed == states.keys(), f"Missing switches: {sorted(states.keys() - observed)}")
    owners = {}
    for line in _read(folder, "verify-owners.txt", started):
        key, member = line.split("\t")
        require(member and member not in owners and key in states, f"Invalid switch owner: {line}")
        owners[member] = key
    require(set(owners.values()) == observed and active <= owners.keys(), "Incomplete switch ownership")
    require({owners[member] for member in active} == {key for key, enabled in states.items() if enabled},
            "Enabled switches and restored components disagree")
    return owners


def _defaults(path):
    selected = set()
    include = False
    for raw in path.read_text(encoding="utf-8-sig").splitlines():
        line = raw.partition(";")[0].strip()
        if line.startswith("["):
            include = line in ("[Profiles.Beta.IncludeMods]", "[Profiles.Story.IncludeMods]")
        elif include and line and not line.startswith("#"):
            selected.add(line.partition("=")[0].strip())
    require(len(selected) == 132, f"Unexpected packaged preset with {len(selected)} components")
    return selected


def verify_switches(root: Path, launch):
    """Cycle every catalog row in both directions inside each renderer process."""
    root = root.resolve(strict=True)
    expected = _defaults(root / "engine/Beta-defaults.ini")
    baseline = None
    pids = set()
    for mode in MODES:
        folder = root / ".test/.cache/Beta" / mode.title()
        started = time.time_ns()
        pid = launch(mode, True)
        require(type(pid) is int and pid > 0 and pid not in pids, "Expected a new renderer process")
        pids.add(pid)
        state, active = _session(folder, mode, pid, started)
        require(active == expected, f"Wrong {mode} components after live checks: {sorted(active ^ expected)}")
        owners = _live(folder, pid, started, state, active)
        if baseline is None:
            baseline = state, owners
        require(baseline == (state, owners), "Beta shortcuts resolved different switches")
    return {"profiles": MODES, "live": len(baseline[0]), "components_restored": len(expected)}
