"""Compare bench_scene Vulkan host present cadence. Check scenes and load separately."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics

WINDOW = 6
HZ = 10_000_000  # count.cpp prints seven decimal places
SHOT_HZ = 20


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def read_watch(path):
    last = -1
    identity = None
    samples = 0
    for line in path.read_text().splitlines():
        stamp, pid, child, desktop = line.split()
        time = float(stamp)
        require(math.isfinite(time) and time >= 0 and time > last, "invalid watch time")
        require(int(pid) > 0 and child == "0" and desktop.startswith("Pair"), "unexpected watch entry")
        require(identity in (None, (pid, desktop)), "mixed watch identities")
        identity = pid, desktop
        last = time
        samples += 1
    require(samples >= 2, "incomplete watch")
    return identity[1], last, samples


def read_trace(path):
    header = None
    rows = []
    shots = []
    with path.open() as stream:
        for line in stream:
            if line.startswith("#"):
                require(not shots, "swapchain changed after capture began")
                header = tuple(map(int, line[1:].split()))
                require(len(header) == 7, "invalid swapchain header")
                rows.clear()  # Even an identical header starts a new swapchain.
                continue
            require(header is not None, "missing swapchain header")
            start, before, end, result, shot = line.strip().split(",")
            start, before, end = (round(float(t) * HZ) for t in (start, before, end))
            require(0 <= start <= before <= end and (not rows or start > rows[-1][0]),
                    "invalid present timestamps")
            require(shot in ("0", "1"), "invalid capture flag")
            if shot == "1":
                shots.append(start)
            rows.append((start, int(result)))
    require(shots, "no captured frame")
    require(header[-1] == 0 and min(header[:2]) > 0, "invalid final swapchain")
    lower = shots[0] - WINDOW * HZ
    require(rows[0][0] <= lower, "less than six seconds on final swapchain")
    window = [(start, result) for start, result in rows if lower <= start < shots[0]]
    # Both ends must be inside the window. Never bridge a failed present.
    intervals = [b - a for (a, ra), (b, rb) in zip(window, window[1:]) if ra == rb == 0]
    require(intervals, "no successful present intervals")
    intervals.sort()
    duration = sum(intervals) / HZ
    count = len(intervals)
    return header, shots, {
        "window_seconds": WINDOW, "capture_seconds": shots[0] / HZ,
        "last_present_seconds": rows[-1][0] / HZ,
        "max_ms": intervals[-1] * 1000 / HZ,
        "successful_presents": sum(result == 0 for _, result in window),
        "failed_presents": sum(result != 0 for _, result in window),
        "intervals": count, "measured_seconds": duration,
        "median_fps": statistics.median(HZ / ticks for ticks in intervals),
        "throughput_fps": count / duration,
        "p99_ms": intervals[math.ceil(0.99 * count) - 1] * 1000 / HZ,
    }


def frames(root, header, shots):
    width, height, _, fmt, *_ = header
    size = ((width + 3) // 4) * ((height + 3) // 4) * 4
    files = sorted(root.glob("*.raw"), key=lambda p: int(p.stem.split("_")[0]))
    require(len(files) == len(shots), "raw frame count mismatch")
    for path, stamp in zip(files, shots):
        tick, w, h, pixel = map(int, path.stem.split("_"))
        require((w, h, pixel) == (width, height, fmt) and path.stat().st_size == size,
                f"wrong frame format or size in {path.name}")
        # Tick truncation precedes CSV timestamp rounding.
        require(tick * HZ <= stamp * SHOT_HZ <= (tick + 1) * HZ,
                f"wrong capture tick in {path.name}")
    return {"first_frame": files[0].name, "frame_sha256": digest(files[0]),
            "capture_tick": int(files[0].stem.split("_")[0]), "frames": len(files)}


def graphics_settings(profile):
    """Compare the recorded INI values. Preserve repeated keys and their sections."""
    keys = set(("width height depth resolution windowed window adaptiveaf vsync verticalsync framerate "
                "framepacing framelimit framelimiter multisampling trails drawdistance "
                "drawdistancetofog renderer hudwidescreen").split())
    result = {}
    paths = sorted(profile.rglob("*.ini"))
    shared = profile.parent.parent / "display.ini"
    if shared.is_file():
        paths.append(shared)
    for path in paths:
        section = ""
        for line in path.read_text(encoding="latin1").splitlines():
            line = line.strip()
            if line.startswith("[") and line.endswith("]"):
                section = line[1:-1].casefold()
                continue
            key, eq, value = line.partition("=")
            key = key.strip().casefold()
            if eq and key in keys:
                source = "@shared/display.ini" if path == shared else path.relative_to(profile).as_posix()
                name = f"{source} [{section}] {key}"
                result.setdefault(name, []).append(value.strip())
    return result


def summarize(directory):
    root = Path(directory).resolve()
    game = root / "game"
    profiles = [p.name for p in (game / "userfiles").iterdir() if p.is_dir()]
    require(len(profiles) == 1, "expected one staged chapter")
    binary = (root / "verified").read_text().strip().lower()
    require(binary == digest(game / "reGTA.exe"), "verified binary hash mismatch")
    desktop, last, samples = read_watch(root / "watch")
    header, shots, stats = read_trace(root / "frames.csv")
    require(last >= stats["capture_seconds"], "watch ends before capture")
    competition = root / "competition.txt"
    # Watch time starts at process launch. The observer starts later. Align
    # their final samples approximately and allow a second on either side.
    upper = last - stats["last_present_seconds"] + stats["capture_seconds"]
    conflicts = competition.read_text().splitlines() if competition.exists() else []
    near = []
    for line in conflicts:
        fields = line.split()
        require(len(fields) >= 3, "invalid competition record")
        when = float(fields[0])
        require(math.isfinite(when) and when >= 0, "invalid competition time")
        if upper - WINDOW - 1 <= when <= upper + 1:
            near.append(fields[1])
    return dict(path=str(root), chapter=profiles[0], binary_sha256=binary,
                recorded_settings=graphics_settings(game / "userfiles" / profiles[0]),
                competition_near_sample=bool(near), nearby_processes=sorted(set(near)),
                desktop=desktop, watch_samples=samples, swapchain=header,
                competition_logged=bool(conflicts),
                **stats, **frames(root, header, shots))


def compare(pairs):
    hashes = None
    desktops = set()
    reports = []
    for chapter, base, candidate in pairs:
        before, after = summarize(base), summarize(candidate)
        require(before["chapter"] == after["chapter"] == chapter, f"{chapter} chapter mismatch")
        for key in ("swapchain", "capture_tick", "window_seconds", "recorded_settings"):
            require(before[key] == after[key], f"{chapter} {key} mismatch")
        current = before["binary_sha256"], after["binary_sha256"]
        require(hashes in (None, current), "mixed binary hashes across pairs")
        hashes = current
        for run in (before, after):
            require(run["desktop"] not in desktops, "reused run")
            desktops.add(run["desktop"])
        delta = {key: 100 * (after[key] / before[key] - 1)
                 for key in ("median_fps", "throughput_fps", "p99_ms")}
        reports.append(dict(chapter=chapter, before=before, after=after, change_percent=delta,
                            same_first_frame=before["frame_sha256"] == after["frame_sha256"]))
    return reports


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runs", type=Path, nargs="*")
    parser.add_argument("--pair", nargs=3, metavar=("CHAPTER", "BEFORE", "AFTER"), action="append")
    parser.add_argument("--json", action="store_true", help="write JSON to stdout")
    args = parser.parse_args(argv)
    if not args.runs and not args.pair:
        parser.error("supply a run directory or --pair CHAPTER BEFORE AFTER")
    try:
        runs = [summarize(path) for path in args.runs]
        pairs = compare(args.pair or [])
    except (OSError, ValueError, OverflowError) as error:
        parser.error(str(error))
    if args.json:
        print(json.dumps(dict(runs=runs, pairs=pairs), indent=2))
        return
    for pair in pairs:
        runs.extend([pair["before"], pair["after"]])
    for run in runs:
        print("{path}  median {median_fps:.2f} FPS  throughput {throughput_fps:.2f} FPS  "
              "p99 {p99_ms:.3f} ms  {intervals} intervals  {failed_presents} failed  "
              "{frames} frames  first SHA256 {frame_sha256}".format(**run))
        if run["competition_near_sample"]:
            print("Warning: possible competing work in sample", run["nearby_processes"])
        elif run["competition_logged"]:
            print("Warning: competition logged")
    for pair in pairs:
        print(pair["chapter"], " ".join(f"{key} {change:+.2f}%"
                                       for key, change in pair["change_percent"].items()),
              "same first frame", pair["same_first_frame"])


if __name__ == "__main__":
    main()
