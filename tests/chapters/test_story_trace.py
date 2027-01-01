"""Separate actual GPU execution from CPU range or descriptor reuse."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/story"))
from check_core import verify_gpu


class GpuTraceTests(unittest.TestCase):
    common = ("chapter model_lookup 8\nchapter sector_replay 4\n"
              "chapter hiz_test 16\nchapter hiz_reject 2\n")
    direct = ("chapter geometry_queue 32\nchapter geometry_batch 2\n"
              "chapter gpu_record 1\nchapter gpu_replay 8\n")
    hosted = ("batch: per frame 40.1 meshes 3.2 calls 21.3 tested 5.2 occluded\n"
              "native-replay: 8.0 meshes/frame, 0 recordings in 240 frames\n")

    def test_direct_evidence(self):
        verify_gpu(self.common + self.direct, "direct")
        for missing in ("gpu_record", "gpu_replay", "geometry_batch", "hiz_reject"):
            with self.assertRaises(ValueError):
                verify_gpu((self.common + self.direct).replace(missing, "material_batch"), "direct")

    def test_hosted_evidence(self):
        verify_gpu(self.common + self.hosted, "hosted")
        for field in ("8.0", "5.2", "40.1"):
            with self.assertRaises(ValueError):
                verify_gpu(self.common + self.hosted.replace(field, "0.0"), "hosted")

    def test_backend_mismatch(self):
        with self.assertRaises(ValueError):
            verify_gpu(self.common + self.hosted, "direct")
        with self.assertRaises(ValueError):
            verify_gpu(self.common + self.direct, "hosted")


if __name__ == "__main__":
    unittest.main()
