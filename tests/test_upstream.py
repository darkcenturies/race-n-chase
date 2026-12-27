from hashlib import sha256
import io
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from tools import check_upstream as upstream


class UpstreamTests(unittest.TestCase):
    def test_archive_update_keeps_old_cache_and_verifies_new_pin(self):
        with TemporaryDirectory() as work:
            root = Path(work)
            old = root / "hez.zip"
            old.write_bytes(b"previous")
            source = root / "download.zip"
            source.write_bytes(b"new")
            pin = sha256(b"new").hexdigest()
            pins = {"hez": {"url": source.as_uri(), "sha256": pin}}
            fetch = (upstream.ROOT / "dependencies/Fetch.cmake").as_posix()
            script = root / "check.cmake"
            script.write_text(f'''cmake_minimum_required(VERSION 3.21)
include("{fetch}")
set(RNC_CACHE_DIR "${{CMAKE_CURRENT_LIST_DIR}}")
set(pins [=[{json.dumps(pins)}]=])
rnc_download(hez ".zip" archive)
file(WRITE "chosen" "${{archive}}")
''', encoding="utf-8")
            command = ["cmake", "-P", str(script)]
            subprocess.run(command, cwd=root, check=True)
            current = root / f"hez-{pin}.zip"
            self.assertEqual(Path((root / "chosen").read_text(encoding="utf-8")), current)
            self.assertEqual(current.read_bytes(), b"new")
            self.assertEqual(old.read_bytes(), b"previous")
            current.write_bytes(b"damaged")
            failed = subprocess.run(command, cwd=root, capture_output=True)
            self.assertNotEqual(failed.returncode, 0)
            self.assertIn(b"SHA-256 mismatch", failed.stderr)

    def test_explicit_game_branches(self):
        self.assertEqual(upstream.BRANCHES, {"engine": "master", "hez": "master",
                                            "rw": "hez-gta", "modloader": "modloader-re3"})
        pin = {"repository": "example/game", "revision": "a" * 40}
        for key, branch in upstream.BRANCHES.items():
            def current(endpoint):
                self.assertEqual(endpoint, "example/game/branches/" + branch)
                return {"commit": {"sha": pin["revision"]}}
            self.assertTrue(upstream.inspect(key, pin, {}, current)[0])

    def test_mixed_forks_renames_and_history_changes(self):
        pin = {"repository": "example/engine", "revision": "a" * 40}
        head = "b" * 40
        comparison = "example/engine/compare/" + pin["revision"] + "..." + head
        paths = upstream.sources()
        for status in ("ahead", "behind", "diverged"):
            def changed(endpoint):
                if endpoint.endswith("/branches/master"):
                    return {"commit": {"sha": head}}
                self.assertEqual(endpoint, comparison)
                return {"status": status, "ahead_by": int(status != "behind"),
                        "behind_by": int(status != "ahead"),
                        "files": [{"filename": "src/extras/startoptions.cpp"},
                                  {"filename": "new.cpp", "previous_filename": "src/vehicles/Automobile.cpp"}]}
            ok, text = upstream.inspect("hez", pin, paths, changed)
            self.assertFalse(ok)
            for term in (status, comparison, "startoptions.cpp", "direct input",
                         "Automobile.cpp", "supplied by engine"):
                self.assertIn(term, text)

    def test_unavailable_reports_failures_and_continues(self):
        with patch.object(upstream.os, "getenv", return_value=None), patch("sys.stdout", new_callable=io.StringIO) as out:
            self.assertEqual(upstream.main(lambda _: {}), 1)
            self.assertEqual(out.getvalue().count("Check failed"), 4)
