"""Exercise the standalone preset on a disposable, isolated test copy.

The caller supplies the approved launcher. It must start --test ... verify,
set BETA_LIVE_CHECK=1 for live runs only, enforce desktop isolation and return
the observed renderer PID after successful exit. Keep the same .test cache.
"""

from pathlib import Path
import time

from verify import require


MODES = ("story", "demo")


def _read(folder, name, started):
    path = folder / name
    require(path.stat().st_mtime_ns >= started, f"Stale {path}")
    return path.read_text(encoding="utf-8-sig").splitlines()


def _session(folder, mode, pid, started):
    result = _read(folder, "verify-result.txt", started)
    require(result[0].startswith(f"pid={pid} ") and "capture=1" in result[0] and
            "settings_match=1" in result[1] and float(result[0].split("distance=")[1].split()[0]) > 0.5 and
            result[3].startswith(f"delivery={int(mode == 'demo')} "), f"Wrong renderer or failed gameplay: {mode}")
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


def _pending(folder, pid, started, states, active):
    report = _read(folder, "live-smoke.txt", started)
    require(report[0] == f"pid={pid}" and report[-1] == "PASS pending_restart=16",
            "Live test did not verify all pending changes")
    restart = set()
    observed = set()
    for line in report[1:-1]:
        if line.startswith(("frontend sprites=", "direct startup,", "Claude default and Alex selection PASS")):
            continue
        key = line.split()[0]
        require(key in states and key not in observed, f"Unexpected or repeated switch: {key}")
        observed.add(key)
        if line == f"{key} saved=1 pending=1 restored=1 RESTART":
            require(states[key], f"Expected enabled default: {key}")
            restart.add(key)
        else:
            require(line.startswith(f"{key} initial={int(states[key])} ") and " toggled=1 " in line and
                    " restored=1 " in line and line.endswith(" PASS"), f"Incomplete live check: {line}")
    require(observed == states.keys() and len(restart) == 16, "Incomplete switch coverage")
    owners = {}
    for line in _read(folder, "verify-owners.txt", started):
        key, member = line.split("\t")
        require(member not in owners and key in states, f"Invalid switch owner: {line}")
        owners[member] = key
    require(set(owners.values()) == observed, "Incomplete switch ownership")
    members = {member for member in active if owners.get(member) in restart}
    require({owners[member] for member in members} == restart, "Restart row missing active components")
    # Pin the audited shipped selection so a missing member on both launches
    # cannot shrink the expected set and silently pass the comparison.
    require(len(active) == 132 and len(members) == 92,
            f"Unexpected preset: {len(active)} active, {len(members)} restart components")
    return restart, members


def _disabled(preset, members):
    # Filter only IncludeMods. Dropping KnownFolders would re-enable disabled
    # loose files through the first-discovery path on the following launch.
    lines = []
    removed = set()
    include = False
    for line in preset.decode("utf-8-sig").splitlines(keepends=True):
        if line.startswith("["):
            include = line.strip() in ("[OpenBeta.Beta.IncludeMods]", "[OpenBeta.Story.IncludeMods]")
        key = line.strip().split("=")[0]
        if include and key in members:
            removed.add(key)
        else:
            lines.append(line)
    require(removed == members, f"Missing preset components: {sorted(members - removed)}")
    return "".join(lines).encode("utf-8")


def verify_restarts(root: Path, launch):
    """Check all pending components as a group across two new launches per profile."""
    root = root.resolve(strict=True)
    scratch = root / ".test"
    ini = root / "race-n-chase.ini"
    shipped = (root / "modloader/.data/Beta-defaults.ini").read_bytes().replace(b"[Profiles.", b"[OpenBeta.")
    baseline = {}
    pids = set()

    def run(mode, live, disabled=False):
        folder = scratch / ".cache/Beta" / mode.title()
        started = time.time_ns()
        pid = launch(mode, live)
        require(isinstance(pid, int) and pid > 0 and pid not in pids, "Expected a new renderer process")
        pids.add(pid)
        state, active = _session(folder, mode, pid, started)
        if live:
            baseline[mode] = (state, active, *_pending(folder, pid, started, state, active))
            return
        expected, components, restart, members = baseline[mode]
        if disabled:
            expected = {key: value and key not in restart for key, value in expected.items()}
            components = components - members
        require(state == expected, f"Wrong {mode} menu after restart")
        require(active == components, f"Wrong {mode} components after restart: {sorted(active ^ components)}")

    for mode in MODES:
        run(mode, True)
    require(baseline["story"] == baseline["demo"], "Beta shortcuts resolved different switches")
    members = baseline["story"][3]
    preset = ini.read_bytes()
    require(ini.resolve(strict=True) == ini and ini.stat().st_nlink == 1 and
            shipped.splitlines() == preset[preset.find(b"[OpenBeta."):].splitlines()[:len(shipped.splitlines())],
            "Expected an isolated copy with the unmodified packaged preset")
    disabled = _disabled(preset, members)
    try:
        ini.write_bytes(disabled)
        for mode in MODES:
            run(mode, False, disabled=True)
    finally:
        ini.write_bytes(preset)
    for mode in MODES:
        run(mode, False)
    return {"profiles": MODES, "live": 37, "restart": sorted(baseline["story"][2]),
            "components_changed": len(members), "components_restored": len(baseline["story"][1])}
