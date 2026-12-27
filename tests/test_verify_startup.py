from contextlib import redirect_stdout
from io import StringIO
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from mods.open_beta.verify_startup import LIMIT_NS, Window, _args, shipped_profiles, verify_startup


class StartupTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.calls = []
        self.pid = 100
        self.fault = None
        self.duration = LIMIT_NS - 1
        self.frequency = LIMIT_NS
        self.fulger_ns = 2 * LIMIT_NS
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
        if profile in ("story", "demo", "preset:Story", "preset:Demo"):
            folder /= ".cache/Beta/" + profile.removeprefix("preset:").title()
        elif profile == "extra" or self.fault == "wrong cache":
            folder /= ".cache/Extra"
        folder.mkdir(parents=True, exist_ok=True)
        demo = profile in ("demo", "preset:Demo")
        duration = self.duration if profile == "story" and self.calls.count(profile) == 2 else 10_000_000
        if warmup:
            duration = LIMIT_NS * 9
        ticks = 11 * self.frequency
        response = ticks + duration * self.frequency // LIMIT_NS
        signal = (f"pid={pid} qpc={response} frequency={self.frequency} before=0 after=1\n")
        if self.fault == "wrong signal PID":
            signal = signal.replace(f"pid={pid}", "pid=1")
        result = (f"pid={pid} frames=200 gameplay=90 distance=2.1 capture=1\n"
                  f"story=0 beta=0 settings_match=1\n"
                  f"delivery={int(demo)} missions={1 if demo else 80}\n")
        if isinstance(self.fault, tuple):
            result = result.replace(*self.fault)
            signal = signal.replace(*self.fault)
        report = folder / "verify-result.txt"
        report.write_text(result)
        frame = folder / "verify-play.ppm"
        frame.write_bytes(b"P6\n2 1\n255\n" + (b"" if self.fault == "truncated" else b"abcdef"))
        interactive = folder / "verify-interactive.txt"
        interactive.write_text(signal)
        for path in (report, frame, interactive):
            mtime = stamp - LIMIT_NS if self.fault == "stale " + path.name else stamp
            os.utime(path, ns=(mtime, mtime))
        if self.fault == "missing signal":
            interactive.unlink()
        if self.fault == "duplicate":
            duplicate = folder / "nested/verify-result.txt"
            duplicate.parent.mkdir()
            duplicate.write_text(result)
        if self.fault == "no window":
            return None
        return Window(pid + int(self.fault == "wrong PID"), 100_000, stamp, ticks,
                      ticks + 12 * self.frequency, self.frequency)

    def verify(self, profiles=None, runs=2):
        with patch("mods.open_beta.verify_startup.time.time_ns", return_value=1) as self.clock, redirect_stdout(StringIO()):
            return verify_startup(self.root, self.profiles if profiles is None else profiles, runs, self.launch,
                                  fulger_ns=self.fulger_ns)

    def test_rounds_include_separate_warmup_and_all_profiles(self):
        report = self.verify()
        self.assertTrue(report["passed"])
        self.assertEqual(self.calls, list(self.profiles) * 3)
        self.assertEqual(report["slowest_warm_ns"], LIMIT_NS - 1)
        self.assertEqual([s["warmup"] for s in report["samples"]], [True] * 4 + [False] * 8)
        self.assertEqual([s["round"] for s in report["samples"]], [0] * 4 + [1] * 4 + [2] * 4)
        self.assertEqual(report["samples"][0]["resolution"], [2, 1])
        self.assertEqual(report["samples"][0]["first_window_ns"], 100_000)
        self.assertEqual(report["samples"][0]["first_interactive_ns"], 9 * LIMIT_NS)

    def test_every_warm_run_must_be_strictly_under_one_second(self):
        for elapsed in (LIMIT_NS, LIMIT_NS + 1):
            with self.subTest(elapsed=elapsed):
                self.calls.clear()
                self.duration = elapsed
                report = self.verify()
                self.assertFalse(report["passed"])
                self.assertEqual(report["slowest_warm_ns"], elapsed)
                self.assertEqual(len(report["samples"]), 12)

    def test_strict_comparison_uses_interactive_counter_instead_of_window(self):
        self.frequency = 10_000_000
        self.fulger_ns = 600_000_000
        for delta in (-100, 0, 100):
            with self.subTest(delta=delta):
                self.calls.clear()
                self.duration = self.fulger_ns + delta
                report = self.verify()
                self.assertEqual(report["passed"], delta < 0)
                self.assertTrue(report["under_one_second"])
                self.assertEqual(report["limit_exclusive_ns"], self.fulger_ns)
                self.assertEqual(report["slowest_warm_ns"], self.duration)

    def test_diagnostics_cannot_claim_a_pass(self):
        self.fulger_ns = None
        report = self.verify()
        self.assertTrue(report["under_one_second"])
        self.assertIsNone(report["passed"])

    def test_invalid_comparison_never_launches(self):
        for self.fulger_ns in (0, -1, True, 1.5):
            with self.subTest(value=self.fulger_ns), self.assertRaises(ValueError):
                self.verify()
        self.assertFalse(self.calls)

    def test_requires_fresh_input_evidence_from_renderer_during_launch(self):
        for fault in ("missing signal", "wrong signal PID", "stale verify-interactive.txt", ("after=1", "after=0"),
                      ("after=1", "after=1 after=2"), ("frequency=1000000000", "frequency=1"),
                      ("qpc=20000000000", "qpc=11000000000"), ("qpc=20000000000", "qpc=24000000000"),
                      ("qpc=20000000000", "qpc=NaN"), ("before=0", "before=-1")):
            with self.subTest(fault=fault), self.assertRaises(ValueError):
                self.fault = fault
                self.calls.clear()
                self.verify(("stock",))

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
        self.assertTrue(self.verify(("preset:Story", "preset:Demo"))["passed"])

    def test_gate_includes_direct_and_all_packaged_profiles(self):
        from mods.open_beta.build import LAUNCH
        self.assertEqual([_args(p) for p in shipped_profiles()], [[], *[[arg] for arg in LAUNCH.values()]])
