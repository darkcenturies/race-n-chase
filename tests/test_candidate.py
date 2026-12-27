import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from standalone import candidate
from tools.collection.build import check_player_hold


class CandidateReview(unittest.TestCase):
    def test_runtime_detection_holds_player_and_next_build(self):
        with tempfile.TemporaryDirectory() as temp, patch.dict(os.environ, LOCALAPPDATA=temp):
            root = Path(temp)
            player = "1" * 64
            with patch.object(subprocess, "check_output", return_value=""):
                candidate.check_runtime_detection(root, player)
            candidate.require_clearance()
            with patch.object(subprocess, "check_output", return_value="123\n"):
                with self.assertRaisesRegex(ValueError, "runtime detection"):
                    candidate.check_runtime_detection(root, player)
            with self.assertRaisesRegex(ValueError, "security review"):
                check_player_hold(player)
            with self.assertRaisesRegex(ValueError, "security review"):
                candidate.candidate({}, root, 100)

    def test_missing_detection_history_blocks_export(self):
        with patch.object(subprocess, "check_output", side_effect=subprocess.TimeoutExpired("scan", 90)):
            with self.assertRaises(subprocess.TimeoutExpired):
                candidate.check_runtime_detection(Path.cwd(), "0" * 64)
