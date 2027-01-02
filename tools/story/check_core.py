"""Verify the final story link inputs and, optionally, live trace logs."""
import argparse
import gpu
from collections import Counter
from pathlib import Path
import re

REQUIRED = set("""
    RncParticleSample RncMotionAttached RncDisplayDesktop RncDisplayLimit RncDisplaySync
    RncSimulate RncRunScripts RncRunUntilYield RncScriptReady RncWheelStep
    RncGameTimeAdvance RncGameTimeMinutesUntil RncGameTimeInRange
    RncGameTimePhase RncGameTimeBlend RncVisibilitySphere
    RncMotionGravity RncMotionIntegrate RncMotionRotate RncMotionImpulse
    RncMotionTorque RncMotionPointSpeed RncMotionFriction
    RncRenderOrder RncStreamChoose RncStreamCoalesce RncRouteSearch RncRouteVelocity
    RncVehicleSpring RncVehicleGearTable RncVehicleGear RncVehicleShift
    RncContactSpeed RncContactRebound RncContactFriction RncContactSlipSquared RncContactTraction
    RncContactAxes RncContactBrake RncContactForces RncContactImpulse RncContactSkid
    RncContactSurface RncContactWheel RncVehicleBias RncVehicleBrake RncVehicleDamping
    RncVehicleRadius RncVehicleTorque RncVehicleTravel
    RncPedFollow RncPedTravel RncPedDriverDoor RncPedPassengerDoor RncPedAlternateExit
    RncPedArrived RncPedBlocker RncPedEscape RncPedFace RncPedInView RncPedSight
    RncPedTargetSide RncPedWalkTask RncPedWanderLink
    RncPedHeadingDelta RncPedSteer RncPedSort RncOcclusionCorner RncSceneBuild RncModelFind RncModelInsert RncSectorBegin RncSectorCommit
""".split())
RAW_MOTION = {"RncRawStep", "RncRawPreview", "RncRawStop"}
EVENTS = ("simulation", "scripts", "dispatch", "motion", "wheel", "clock", "visibility",
          "render", "stream", "mods", "gpu_draw", "gpu_submit", "gpu_present", "vehicle", "routes",
          "contact", "ped", "cull", "scene", "scene_replay", "gpu_group")


def verify_inputs(work, chapters, symbols):
    refs = {chapter: set() for chapter in chapters}
    defs = Counter()
    tracked = REQUIRED | RAW_MOTION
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
                if name not in tracked:
                    continue
                if section > 0:
                    if obj.parent != work:
                        raise ValueError(f"{name} defined by private adapter {obj}")
                    defs[name] += 1
                elif section == 0 and owner in refs:
                    refs[owner].add(name)
    gpu.validate(hosted, "sa")
    if defs != Counter(tracked):
        raise ValueError(f"Expected a single definition for each shared operation, got {defs}")
    for name, calls in refs.items():
        expected = REQUIRED if name == "iii" else tracked
        missing = expected - calls
        if missing:
            raise ValueError(f"{name} missing shared operations {sorted(missing)}")
        print(f"{name}: {len(calls)} shared operations linked")


def verify_gpu(data, backend):
    required = ("model_lookup", "sector_replay", "hiz_test", "hiz_reject")
    if backend == "direct":
        required += ("geometry_queue", "geometry_batch", "gpu_record", "gpu_replay")
    elif backend == "hosted":
        batches = re.findall(r"batch: per frame ([0-9.]+) meshes ([0-9.]+) calls "
                             r"([0-9.]+) tested ([0-9.]+) occluded", data)
        if not any(float(m) > float(c) > 0 and float(t) >= float(o) > 0
                   for m, c, t, o in batches):
            raise ValueError("No hosted batch with fewer calls than meshes and depth rejection")
        replay = re.findall(r"native-replay: ([0-9.]+) meshes/frame, [0-9]+ recordings in ([0-9]+) frames", data)
        if not any(float(meshes) > 0 and int(frames) > 1 for meshes, frames in replay):
            raise ValueError("No hosted command reuse")
    else:
        raise ValueError(f"Unknown GPU backend {backend}")
    for event in required:
        if not re.search(r"chapter " + event + r" [1-9][0-9]*\b", data):
            raise ValueError(f"No {backend} evidence for {event}")


def verify_log(path, backend=None):
    data = path.read_text(errors="replace")
    if re.search(r"chapter (?:script|mission|stream)(?:_\w+)?_error\b", data):
        raise ValueError(f"{path} reported a script error")
    for event in EVENTS:
        counts = re.findall(r"chapter " + event + r" (\d+)", data)
        if not counts or max(map(int, counts)) < 2:
            raise ValueError(f"{path} did not repeatedly exercise {event}")
    if backend:
        verify_gpu(data, backend)
        print(f"{path}: {backend} GPU coverage observed")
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
    parser.add_argument("--work", type=Path, default=work)
    parser.add_argument("--report", type=Path, action="append", default=[])
    for backend in ("direct", "hosted"):
        parser.add_argument("--" + backend, type=Path, action="append", default=[])
    args = parser.parse_intermixed_args()
    verify_inputs(args.work.resolve(), ("iii", *games), symbols)
    for path in args.logs:
        verify_log(path)
    for backend in ("direct", "hosted"):
        for path in getattr(args, backend):
            verify_log(path, backend)
    for path in args.report:
        verify_report(path)
