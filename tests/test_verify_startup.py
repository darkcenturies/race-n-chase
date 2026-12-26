from contextlib import redirect_stdout
from io import StringIO
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from standalone.verify_startup import LIMIT_NS, Window, _args, shipped_profiles, verify_startup


class StartupTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.calls = []
        self.pid = 100
        self.fault = None
        self.duration = LIMIT_NS - 1
        self.profiles = ("stock", "story", "demo", "extra")

    def launch(self, profile):
        warmup = profile not in self.calls
        self.calls.append(profile)
        self.pid += 1
        pid = self.pid
        # Deterministic wall clock, independent of the high-resolution timer.
        stamp = pid * LIMIT_NS
        self.clock.return_value = stamp
        folder = self.root / ".test"
        if profile in ("story", "demo"):
            folder /= ".cache/Beta/" + profile.title()
        elif profile == "extra" or self.fault == "wrong cache":
            folder /= ".cache/Extra"
        folder.mkdir(parents=True, exist_ok=True)
        demo = profile == "demo"
        result = (f"pid={pid} frames=200 gameplay=90 distance=2.1 capture=1\n"
                  f"story=0 beta=0 settings_match=1\n"
                  f"delivery={int(demo)} missions={1 if demo else 80}\n")
        if isinstance(self.fault, tuple):
            result = result.replace(*self.fault)
        report = folder / "verify-result.txt"
        report.write_text(result)
        frame = folder / "verify-play.ppm"
        frame.write_bytes(b"P6\n2 1\n255\n" + (b"" if self.fault == "truncated" else b"abcdef"))
        for path in (report, frame):
            mtime = stamp - LIMIT_NS if self.fault == "stale " + path.name else stamp
            os.utime(path, ns=(mtime, mtime))
        if self.fault == "duplicate":
            duplicate = folder / "nested/verify-result.txt"
            duplicate.parent.mkdir()
            duplicate.write_text(result)
        if self.fault == "no window":
            return None
        duration = self.duration if profile == "story" and self.calls.count(profile) == 2 else 10
        if warmup:
            duration = LIMIT_NS * 9
        return Window(pid + int(self.fault == "wrong PID"), duration, stamp)

    def verify(self, profiles=None, runs=2):
        with patch("standalone.verify_startup.time.time_ns", return_value=1) as self.clock, redirect_stdout(StringIO()):
            return verify_startup(self.root, self.profiles if profiles is None else profiles, runs, self.launch)

    def test_rounds_include_separate_warmup_and_all_profiles(self):
        report = self.verify()
        self.assertTrue(report["passed"])
        self.assertEqual(self.calls, list(self.profiles) * 3)
        self.assertEqual(report["slowest_warm_ns"], LIMIT_NS - 1)
        self.assertEqual([s["warmup"] for s in report["samples"]], [True] * 4 + [False] * 8)
        self.assertEqual([s["round"] for s in report["samples"]], [0] * 4 + [1] * 4 + [2] * 4)
        self.assertEqual(report["samples"][0]["resolution"], [2, 1])

    def test_every_warm_run_must_be_strictly_under_one_second(self):
        for elapsed in (LIMIT_NS, LIMIT_NS + 1):
            with self.subTest(elapsed=elapsed):
                self.calls.clear()
                self.duration = elapsed
                report = self.verify()
                self.assertFalse(report["passed"])
                self.assertEqual(report["slowest_warm_ns"], elapsed)
                self.assertEqual(len(report["samples"]), 12)

    def test_reject_incomplete_or_wrong_gameplay_even_in_warmup(self):
        for fault in ("wrong PID", "no window", "stale verify-result.txt", "stale verify-play.ppm",
                      "truncated", "wrong cache", ("settings_match=1", "settings_match=0"),
                      ("distance=2.1", "distance=0.5"), ("distance=2.1", "distance=inf"),
                      ("gameplay=90", "gameplay=0"), ("missions=80", "missions=1"),
                      ("capture=1", "capture=0"), "duplicate"):
            with self.subTest(fault=fault), self.assertRaises(ValueError):
                self.fault = fault
                self.calls.clear()
                self.verify(("stock",))

    def test_bad_rounds_or_profiles_never_launch(self):
        for profiles, runs in (((), 1), (("demo",), 0), (("story", "story"), 2), (("stock", "--session"), 1)):
            with self.subTest(profiles=profiles), self.assertRaises(ValueError):
                self.verify(profiles, runs)
        self.assertFalse(self.calls)

    def test_profile_arguments(self):
        self.assertEqual(_args("preset:My Preset"), ["--preset", "My Preset"])
        with self.assertRaises(ValueError):
            _args('preset:My" --session')
        self.assertEqual(_args("stock"), [])
        self.assertEqual(_args("extra"), ["--extra"])

    def test_gate_includes_direct_and_all_packaged_profiles(self):
        from standalone.build import LAUNCH
        self.assertEqual([_args(p) for p in shipped_profiles()], [[], *[[arg] for arg in LAUNCH.values()]])
