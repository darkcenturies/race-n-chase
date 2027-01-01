"""Verify the final story link inputs and, optionally, live trace logs."""
import argparse
import gpu
from collections import Counter
from pathlib import Path
import re

REQUIRED = set("""
    RncSimulate RncRunScripts RncRunUntilYield RncScriptReady RncWheelStep
    RncGameTimeAdvance RncGameTimeMinutesUntil RncGameTimeInRange
    RncGameTimePhase RncGameTimeBlend RncVisibilitySphere
    RncMotionGravity RncMotionIntegrate RncMotionRotate RncMotionImpulse
    RncMotionTorque RncMotionPointSpeed RncMotionFriction
    RncRenderOrder RncStreamChoose RncStreamCoalesce RncRouteSearch RncRouteVelocity
    RncVehicleSpring RncVehicleGearTable RncVehicleGear RncVehicleShift
    RncContactSpeed RncContactRebound RncContactFriction RncContactSlipSquared RncContactTraction
    RncPedHeadingDelta RncPedSteer RncPedSort RncOcclusionCorner RncSceneBuild
""".split())
EVENTS = ("simulation", "scripts", "dispatch", "motion", "wheel", "clock", "visibility",
          "render", "stream", "mods", "gpu_draw", "gpu_submit", "gpu_present", "vehicle", "routes",
          "contact", "ped", "cull", "scene", "scene_replay", "gpu_group")


def verify_inputs(work, chapters, symbols):
    refs = {chapter: set() for chapter in chapters}
    defs = Counter()
    hosted = set()
    for file in ("native.rsp", "inputs.rsp"):
        for arg in (work / file).read_text().splitlines():
            if not arg.lower().endswith('.obj"') or not arg.startswith('"'):
                continue
            obj = Path(arg[1:-1])
            if not obj.is_relative_to(work):
                continue
            owner = obj.parent.name
            for _, section, raw in symbols(obj.read_bytes()):
                if owner == "sa" and section == 0:
                    hosted.add(raw)
                name = raw.decode("ascii", "ignore")
                if name not in REQUIRED:
                    continue
                if section > 0:
                    if obj.parent != work:
                        raise ValueError(f"{name} defined by private adapter {obj}")
                    defs[name] += 1
                elif section == 0 and owner in refs:
                    refs[owner].add(name)
    gpu.validate(hosted, "sa")
    if defs != Counter(REQUIRED):
        raise ValueError(f"Expected a single definition for each shared operation, got {defs}")
    for name, calls in refs.items():
        missing = REQUIRED - calls
        if missing:
            raise ValueError(f"{name} missing shared operations {sorted(missing)}")
        print(f"{name}: {len(calls)} shared operations linked")


def verify_log(path):
    data = path.read_text(errors="replace")
    if "chapter script_error" in data:
        raise ValueError(f"{path} reported a script error")
    for event in EVENTS:
        counts = re.findall(r"chapter " + event + r" (\d+)", data)
        if not counts or max(map(int, counts)) < 2:
            raise ValueError(f"{path} did not repeatedly exercise {event}")
    print(f"{path}: all shared systems observed")


def verify_report(path):
    fields = dict(line.split("=", 1) for line in path.read_text().splitlines() if "=" in line)
    if (fields.get("complete") != "1" or fields.get("player_seen") != "1" or
            fields.get("world_source") != "simulation" or
            int(fields.get("callbacks", 0)) < 2 or
            fields.get("world_ticks") != fields.get("callbacks") or
            min(int(fields.get(key, 0)) for key in ("mission_ticks", "vehicle_ticks")) < 1):
        raise ValueError(f"{path} lacks a complete vehicle and mission report")
    print(f"{path}: {fields['callbacks']} simulation callbacks, shutdown confirmed")


if __name__ == "__main__":
    from story_link import work, games, symbols
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="*", type=Path)
    parser.add_argument("--report", type=Path, action="append", default=[])
    args = parser.parse_intermixed_args()
    verify_inputs(work, ("iii", *games), symbols)
    for path in args.logs:
        verify_log(path)
    for path in args.report:
        verify_report(path)
