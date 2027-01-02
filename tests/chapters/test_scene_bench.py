"""Synthetic bench_scene output. No game or Vulkan runtime required."""
import contextlib
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/story"))
import scene_bench as bench


HEADER = "# 8 8 1 44 17 0 0\n"


def row(t, result=0, shot=0):
    return f"{t},{t},{t},{result},{shot}\n"


class SceneBenchTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def fixture(self, name, binary=b"base", capture=8, mode=1):
        root = self.root / name
        (root / "game/userfiles/test").mkdir(parents=True)
        (root / "game/reGTA.exe").write_bytes(binary)
        (root / "verified").write_text(hashlib.sha256(binary).hexdigest())
        (root / "watch").write_text(f"0 1 0 Pair{name}\n10 1 0 Pair{name}\n")
        (root / f"{capture*20}_8_8_44.raw").write_bytes(bytes(16))
        header = HEADER.replace(" 1 44", f" {mode} 44")
        (root / "frames.csv").write_text(
            HEADER + row(0) + header + row(1) + row(2) + row(2.1) + row(2.2, -1) +
            row(4) + row(4.2) + row(7) + row(capture, shot=1) + row(9.5))
        return root

    def test_only_adjacent_successes_before_capture(self):
        run = bench.summarize(self.fixture("a"))
        self.assertEqual(run["intervals"], 3)
        self.assertEqual(run["successful_presents"], 5)
        self.assertEqual(run["failed_presents"], 1)
        self.assertEqual(run["median_fps"], 5)
        self.assertAlmostEqual(run["throughput_fps"], 3 / 3.1)
        self.assertEqual(run["p99_ms"], 2800)
        self.assertEqual(run["frame_sha256"], hashlib.sha256(bytes(16)).hexdigest())

    def test_competing_processes_and_hitches(self):
        root = self.fixture("competition")
        events = root / "competition.txt"
        events.write_text("0.3 example.exe 101\n")
        result = bench.summarize(root)
        self.assertTrue(result["competition_logged"])
        self.assertFalse(result["competition_near_sample"])
        self.assertEqual(result["max_ms"], 2800)
        events.write_text("3.4 example.exe 101\n5.6 example.exe 101\n")
        result = bench.summarize(root)
        self.assertTrue(result["competition_near_sample"])
        self.assertEqual(result["nearby_processes"], ["example.exe"])

    def test_nearest_rank(self):
        trace = self.fixture("a") / "frames.csv"
        trace.write_text(HEADER + "".join(row(i / 100) for i in range(100)) +
                         row(3) + row(6, shot=1))
        self.assertEqual(bench.read_trace(trace)[2]["p99_ms"], 10)

    def test_same_header_still_resets_window(self):
        trace = self.fixture("a") / "frames.csv"
        trace.write_text(HEADER + row(0) + HEADER + row(4) + row(5) + row(8, shot=1))
        with self.assertRaisesRegex(ValueError, "six seconds"):
            bench.read_trace(trace)

    def test_reject_bad_evidence(self):
        for name, file in enumerate(["verified", "watch", "160_8_8_44.raw", "frames.csv"]):
            with self.subTest(file=file):
                run = self.fixture(str(name))
                (run / file).write_bytes(b"")
                with self.assertRaises(ValueError):
                    bench.summarize(run)

    def test_shared_display_changes(self):
        left, right = self.fixture("a"), self.fixture("b")
        for root in (left, right):
            path = root / "game/display.ini"
            path.write_text("[Display]\nWindow=Desktop\nFrameLimit=165\nAdaptiveAF=0\n")
        bench.compare([("test", left, right)])
        for k,v in (("FrameLimit","0"), ("Window","Chapter"), ("AdaptiveAF","8")):
            with self.subTest(key=k):
                path.write_text((left / "game/display.ini").read_text()+f"{k}={v}\n")
                with self.assertRaisesRegex(ValueError, "recorded_settings"):
                    bench.compare([("test", left, right)])

    def test_changed_draw_distance(self):
        left, right = self.fixture("a"), self.fixture("b")
        for root in (left, right):
            path = root / "game/userfiles/test/options.ini"
            path.write_text("[Display]\nDrawDistance=2\n[Effects]\nTrails=1\n")
        bench.compare([("test", left, right)])
        path.write_text("[Display]\nDrawDistance=1\n[Effects]\nTrails=1\n")
        with self.assertRaisesRegex(ValueError, "recorded_settings"):
            bench.compare([("test", left, right)])

    def test_mismatched_pairs(self):
        base = self.fixture("a")
        for reason, key, other in [
            ("reused", "test", base),
            ("chapter", "wrong", self.fixture("b")),
            ("swapchain", "test", self.fixture("c", mode=2)),
            ("capture_tick", "test", self.fixture("d", capture=9)),
        ]:
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                bench.compare([(key, base, other)])

    def test_mixed_hashes(self):
        with self.assertRaisesRegex(ValueError, "mixed binary"):
            bench.compare([("test", self.fixture("a"), self.fixture("b", b"new")),
                           ("test", self.fixture("c"), self.fixture("d", b"other"))])

    def test_json_pairs(self):
        args = ["--json"]
        for name in ("one", "two"):
            base = self.fixture(name)
            after = self.fixture(name + "after", b"new")
            (after / "160_8_8_44.raw").write_bytes(b"a" * 16)
            args.extend(["--pair", "test", str(base), str(after)])
        with contextlib.redirect_stdout(io.StringIO()) as out:
            bench.main(args)
        pairs = json.loads(out.getvalue())["pairs"]
        self.assertEqual(len(pairs), 2)
        self.assertFalse(pairs[0]["same_first_frame"])
        self.assertEqual(pairs[1]["change_percent"]["median_fps"], 0)


if __name__ == "__main__":
    unittest.main()
