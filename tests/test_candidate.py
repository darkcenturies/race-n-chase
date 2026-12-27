import os
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import prepare
from standalone import candidate
from tools.collection.build import check_player_hold


class CandidateReview(unittest.TestCase):
    def test_only_pinned_cache_files_enter_the_candidate(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)
            target = source / "staged"
            title = source / "title.ppm"
            title.write_bytes(b"fixture")
            (source / "unexpected.h").write_bytes(b"unexpected")
            pins = {name: candidate.digest(title) for name in ("title.ppm", "engine.zip")}
            with patch.object(candidate, "cache_pins", return_value=pins):
                candidate.stage_cache(source, target)
                self.assertEqual(list(target.iterdir()), [target / title.name])
                with self.assertRaisesRegex(ValueError, "resolved cache contents"):
                    candidate.resolved_cache(target)
                # The normal pinned fetcher may have supplied a missing archive.
                archive = target / "engine.zip"
                archive.write_bytes(title.read_bytes())
                self.assertEqual(candidate.resolved_cache(target),
                                 {"cache/" + k: v for k, v in pins.items()})
                archive.write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "differs from its pin"):
                    candidate.resolved_cache(target)
                title.write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "Unverified cache input"):
                    candidate.stage_cache(source, source / "retry")

    def test_compiler_include_directory_contains_only_verified_headers(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)
            target = source / "includes"
            pins = {}
            for name in ("metahost.h", "mscoree.h"):
                path = source / name
                path.write_bytes(name.encode())
                pins[name] = {"sha256": candidate.digest(path)}
            (source / "unrelated.h").write_bytes(b"unexpected")
            with patch.object(prepare.json, "loads", return_value=pins):
                prepare.stage_netfx(source, target)
                self.assertEqual({p.name: {"sha256": candidate.digest(p)}
                                  for p in target.iterdir()}, pins)
                with self.assertRaises(FileExistsError):
                    prepare.stage_netfx(source, target)
                (source / "mscoree.h").write_bytes(b"changed")
                with self.assertRaisesRegex(ValueError, "Unexpected SDK header"):
                    prepare.stage_netfx(source, source / "retry")

    def test_evidence_survives_scratch_cleanup_without_binaries(self):
        with tempfile.TemporaryDirectory() as temp, patch.dict(os.environ, LOCALAPPDATA=temp):
            with tempfile.TemporaryDirectory(dir=temp) as work:
                root = Path(work)
                exe = root / "re3.exe"
                exe.write_bytes(b"fixture only")
                sha = candidate.digest(exe)
                compiled = {"source": "main", "files": {candidate.HOST: sha}, "symbols": "symbols"}
                manifest = {"re3.exe": sha, "re3.pdb": "symbols"}
                evidence = candidate.record_evidence("main", "pack", manifest, compiled, {}, {})
                with self.assertRaisesRegex(ValueError, "identity mismatch"):
                    candidate.record_evidence("main", "pack", dict(manifest, **{"re3.exe": "bad"}),
                                              compiled, {}, {})
            self.assertEqual(json.loads(evidence.read_bytes())["files"], manifest)
            self.assertEqual(list(evidence.parent.iterdir()), [evidence])
            self.assertNotIn("fixture only", evidence.read_text())

    def test_export_rejects_replaced_files_and_sidecars(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            archive, updater = root / "test.zip", root / "updater.exe"
            for path in (archive, updater):
                path.write_bytes(b"fixture")
                path.with_suffix(path.suffix + ".sha256").write_text(candidate.digest(path) + "  " + path.name)
            archive.with_suffix(".manifest.json").write_text("{}")
            player = root / "re3.exe"
            player.write_bytes(b"player")
            sha = candidate.digest(player)
            files = candidate.package_hashes(archive, updater, candidate.digest(updater))
            self.assertEqual(len(files), 5)
            candidate.verify_export(root, root, files, sha)
            for name in [*files, player.name]:
                with self.subTest(name=name):
                    target = root / name
                    original = target.read_bytes()
                    target.write_bytes(b"changed")
                    with self.assertRaisesRegex(ValueError, "changed"):
                        candidate.verify_export(root, root, files, sha)
                    target.write_bytes(original)
            archive.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "Checksum mismatch"):
                candidate.package_hashes(archive, updater, candidate.digest(updater))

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
