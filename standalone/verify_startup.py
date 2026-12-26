"""Time the first GTA III window in a disposable standalone extraction.

Run with python -m standalone.verify_startup --root STAGE --game GAME --report FILE
on Windows with pywin32 and psutil. Keep the same .test cache throughout.
"""

import argparse
import gzip
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import time
from typing import NamedTuple
from uuid import uuid4
from xml.etree import ElementTree

from verify import digest, require


LIMIT_NS = 1_000_000_000


def shipped_profiles():
    from standalone.build import LAUNCH
    return ("stock", *(flag.removeprefix("--") for flag in LAUNCH.values()))


class Window(NamedTuple):
    pid: int
    elapsed_ns: int  # monotonic time from CreateProcess to first observed HWND
    started_ns: int  # wall clock at CreateProcess, for file freshness only


def _args(profile):
    if profile == "stock":
        return []  # Exercise the actual direct launch path.
    if profile.startswith("preset:"):
        name = profile.removeprefix("preset:")
        require(name == name.strip() and re.fullmatch(r"[a-zA-Z0-9 _-]{1,48}", name),
                f"Invalid preset name {name!r}")
        return ["--preset", name]
    require(re.fullmatch(r"[a-z][a-z0-9-]*", profile) and profile not in ("session", "test", "icons", "preset"),
            f"Invalid startup profile {profile!r}")
    return ["--" + profile]


def _gameplay(root, profile, window):
    cache = root / ".test"
    # A previous profile can leave a perfectly valid report on this same cache.
    reports = [p for p in cache.rglob("verify-result.txt") if p.stat().st_mtime_ns >= window.started_ns]
    require(len(reports) == 1, f"{profile}: expected one fresh gameplay report")
    report = reports[0]
    folder = report.parent
    mode = profile.removeprefix("preset:").lower()
    expected = cache
    if profile in ("story", "demo"):
        expected = cache / ".cache/Beta" / mode.title()
    elif profile != "stock" and not profile.startswith("preset:"):
        expected = cache / ".cache" / mode.title()
    require(folder == expected, f"{profile}: unexpected cache {folder}")
    fields = dict(item.split("=", 1) for item in report.read_text(encoding="utf-8-sig").split() if "=" in item)
    require(fields.get("pid") == str(window.pid) and fields.get("capture") == "1"
            and fields.get("settings_match") == "1" and int(fields.get("gameplay", 0)) > 0,
            f"{profile}: wrong renderer or failed gameplay verification")
    distance = float(fields.get("distance", 0))
    require(math.isfinite(distance) and distance > .5, f"{profile}: no player movement")
    demo = profile == "demo"
    require(fields.get("delivery") == str(int(demo)) and fields.get("missions") == ("1" if demo else "80"),
            f"{profile}: unexpected campaign")
    frame = folder / "verify-play.ppm"
    require(frame.is_file() and frame.stat().st_mtime_ns >= window.started_ns, f"{profile}: stale gameplay frame")
    with frame.open("rb") as f:
        require(f.readline(8) == b"P6\n", f"{profile}: invalid capture")
        width, height = map(int, f.readline(32).split())
        require(0 < width <= 8192 and 0 < height <= 8192 and f.readline(8) == b"255\n"
                and frame.stat().st_size == f.tell() + 3 * width * height, f"{profile}: incomplete capture")
    menu = folder / "verify-menu.ppm"
    menu_ns = menu.stat().st_mtime_ns - window.started_ns if menu.is_file() else -1
    return {"distance": distance, "gameplay_frames": int(fields["gameplay"]),
            "menu_capture_ns": menu_ns if menu_ns >= 0 else None, "resolution": [width, height]}


def verify_startup(root, profiles, runs, launch):
    """launch(profile) must return Window after isolated, successful game exit."""
    profiles = tuple(profiles)
    require(type(runs) is int and runs > 0 and profiles and len(set(profiles)) == len(profiles),
            "Supply unique profiles and at least one measured round")
    for profile in profiles:
        _args(profile)
    samples = []
    for index in range(runs + 1):
        for profile in profiles:
            before = time.time_ns()
            window = launch(profile)
            require(isinstance(window, Window) and all(type(v) is int and v > 0 for v in window)
                    and before <= window.started_ns <= time.time_ns(), f"{profile}: invalid observation")
            evidence = _gameplay(root, profile, window)
            samples.append({"profile": profile, "round": index, "warmup": index == 0,
                            "pid": window.pid, "first_window_ns": window.elapsed_ns, **evidence})
            print(f"{profile} round {index} window {window.elapsed_ns / 1e6:.3f} ms", flush=True)
    worst = max(s["first_window_ns"] for s in samples if not s["warmup"])
    return {"passed": worst < LIMIT_NS, "limit_exclusive_ns": LIMIT_NS,
            "slowest_warm_ns": worst, "samples": samples}


def _isolated(root, command, env):
    """Use a fresh unswitched WinSta0 desktop, with a preflight window on it."""
    import psutil
    import win32api as api
    import win32con as con
    import win32event as event
    import win32gui as gui
    import win32job as jobs
    import win32process as process
    import win32service as service

    def name(handle):
        return service.GetUserObjectInformation(handle, 2)

    def active():
        current = service.OpenInputDesktop(0, False, 1)
        try:
            return name(current)
        finally:
            current.CloseDesktop()

    original = active()
    local = service.GetThreadDesktop(api.GetCurrentThreadId())
    desk = "Startup" + uuid4().hex
    isolated = service.CreateDesktop(desk, 0, 0x1ff, None)

    def windows():
        api.SetLastError(0)
        try:
            return isolated.EnumDesktopWindows()
        except gui.error as exc:
            if exc.winerror:
                raise
            return []

    def run(argv, probe):
        # Only this launch and its descendants are stopped on a failed check.
        job = jobs.CreateJobObject(None, "Startup" + uuid4().hex)
        info = jobs.QueryInformationJobObject(job, jobs.JobObjectExtendedLimitInformation)
        info["BasicLimitInformation"]["LimitFlags"] |= jobs.JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
        jobs.SetInformationJobObject(job, jobs.JobObjectExtendedLimitInformation, info)
        si = process.STARTUPINFO()
        si.lpDesktop = "WinSta0\\" + desk
        si.dwFlags = con.STARTF_USESHOWWINDOW
        si.wShowWindow = con.SW_HIDE
        flags = con.CREATE_NO_WINDOW | con.CREATE_SUSPENDED
        line = subprocess.list2cmdline(argv)
        require(active() == original and name(local) == original != desk and name(isolated) == desk,
                "Desktop isolation failed")
        observed = None
        started = time.time_ns()
        start = time.perf_counter_ns()
        handle, thread, pid, _ = process.CreateProcess(argv[0], line, None, None, False, flags, env, str(root), si)
        try:
            try:
                jobs.AssignProcessToJobObject(job, handle)
            except BaseException:
                process.TerminateProcess(handle, 1)
                raise
            process.ResumeThread(thread)
            while event.WaitForSingleObject(handle, 15 if observed else 1) == event.WAIT_TIMEOUT:
                require(active() == original, "Input desktop changed")
                require(time.perf_counter_ns() - start < (10 if probe else 330) * LIMIT_NS,
                        "Startup verification timed out")
                for hwnd in windows():
                    try:
                        _, owner = process.GetWindowThreadProcessId(hwnd)
                        if probe:
                            if owner != pid or gui.GetWindowText(hwnd) != desk:
                                continue
                        elif gui.GetClassName(hwnd).lower() != "grand theft auto 3":
                            continue
                        elapsed = time.perf_counter_ns() - start
                        require(not gui.IsWindowVisible(hwnd) and gui.GetForegroundWindow() != hwnd,
                                "Game or probe window became visible or active")
                        if observed:
                            require(observed.pid == owner, "More than one game process")
                            continue
                        require(hwnd in windows() and hwnd not in local.EnumDesktopWindows(),
                                "Window is on the wrong desktop")
                        child = psutil.Process(owner)
                        require((owner == pid or child.ppid() == pid) and Path(child.exe()).samefile(argv[0]),
                                "Unexpected window owner")
                        observed = Window(owner, elapsed, started)
                    except gui.error:
                        if gui.IsWindow(hwnd):
                            raise
            require(active() == original and process.GetExitCodeProcess(handle) == 0 and observed,
                    "No verified hidden window or process failed")
            return observed
        finally:
            job.Close()
            thread.Close()
            handle.Close()

    try:
        # Never launch the player until the hidden test window has been seen.
        probe = ("import win32gui as g,win32service as s,win32api as a,time,sys;"
                 f"s.GetUserObjectInformation(s.GetThreadDesktop(a.GetCurrentThreadId()),2)=={desk!r} or sys.exit(1);"
                 f"h=g.CreateWindow('STATIC',{desk!r},0,0,0,1,1,0,0,0,None);time.sleep(.4)")
        run([sys.executable, "-I", "-B", "-c", probe], True)
        return run(command, False)
    finally:
        isolated.CloseDesktop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--game", type=Path, required=True)
    parser.add_argument("--profile", action="append",
                        help="Diagnostic profile or preset:NAME (default direct and every shortcut)")
    parser.add_argument("--runs", type=int, default=3, help="Timed runs per profile after one warm-up")
    parser.add_argument("--dxvk", action="store_true", help="Use the packaged verification translator")
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    from standalone.build import scan_staging
    from tools.collection.build import check_player_hold

    root, game = args.root.resolve(strict=True), args.game.resolve(strict=True)
    require(root != game and game.is_dir(), "Supply a separate classic installation")
    player = root / "re3.exe"
    layout = ElementTree.fromstring(gzip.decompress((root / "modloader/.data/layout.gz").read_bytes()))
    expected = layout.attrib["player"]
    scan_staging(root, expected)
    env = dict(os.environ, ALSOFT_DRIVERS="null", RNC_VERIFY_SCROLL="0", BETA_LIVE_CHECK="0",
               RNC_VERIFY_DXVK="1" if args.dxvk else "0")

    def launch(profile):
        check_player_hold(expected)
        require(digest(player) == expected, "Player changed after scan")
        return _isolated(root, [str(player), *_args(profile), "--test", str(game), "verify"], env)

    profiles = args.profile or shipped_profiles()
    result = verify_startup(root, profiles, args.runs, launch)
    result["release_coverage"] = args.runs >= 3 and set(shipped_profiles()).issubset(profiles)
    result.update(player=expected, renderer="D3D9 via DXVK" if args.dxvk else "D3D9")
    args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    if not result["passed"]:
        raise SystemExit("Warm startup took at least one second")


if __name__ == "__main__":
    main()
