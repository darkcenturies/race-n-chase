import os
import json
from pathlib import Path
import subprocess
import shutil
import tempfile
import unittest
from unittest.mock import patch

from mods.open_beta import candidate
from tools.collection.build import check_player_hold


class CandidateReview(unittest.TestCase):
    def test_collection_inputs_are_restricted_to_the_asset_list(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            source = root / "mods/open_beta"
            source.mkdir(parents=True)
            (source / "additions.json").write_text(json.dumps({"assets": ["modloader/test.dat"]}))
            for name in ("data/timecyc.dat", "data/particle.cfg", "modloader/test.dat",
                         "modloader/shared/PixelGFX/PixelGFX.ini"):
                (root / name).parent.mkdir(parents=True, exist_ok=True)
                (root / name).write_bytes(b"fixture")
            staged = root / "staged"
            candidate.collect({"collection": root, "game": root}, root, staged)
            self.assertEqual({p.relative_to(staged).as_posix() for p in staged.rglob("*") if p.is_file()},
                             {"modloader/test.dat", "shared/GTA III/data/timecyc.dat",
                              "shared/GTA III/data/particle.cfg"})

    def test_export_requires_a_distinct_player_and_no_qa_payloads(self):
        manifest = {"re3.exe": "release", "re3.pdb": "required-by-redux"}
        compiled = {"target": "player", "files": {candidate.HOST: "release"}}
        candidate.check_player_export(compiled, manifest, "qa")
        for target in ("qa", None):
            with self.assertRaisesRegex(ValueError, "Only the player"):
                candidate.check_player_export(dict(compiled, target=target), manifest, "qa")
        with self.assertRaisesRegex(ValueError, "QA or mismatched"):
            candidate.check_player_export(compiled, manifest, "release")
        for path in ("slot-test.enabled", "qa.zip", "modloader/test.pdb", "verify-play.ppm", "test.OBJ"):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "developer file"):
                candidate.check_player_export(compiled, {**manifest, path: "extra"}, "qa")

    @unittest.skipUnless(os.name == "nt", "Windows profile launcher")
    def test_player_launcher_rejects_automation_before_opening_a_window(self):
        from tools.collection.build import build_profile_library
        compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            build_profile_library(root, integrated=True, standalone=True, player=True)
            probe = root / "Probe.cs"
            probe.write_text("""
using GtaCollection;
class Probe {
    static int Main(string[] args) {
        return FirstLaunch.Run(args, profile => 9, action => { throw new System.Exception(); });
    }
}
""")
            subprocess.run([compiler, "/nologo", "/addmodule:Collection.netmodule", probe.name],
                           cwd=root, check=True)
            for mode in ("--stock", "--demo", "--story", "--forever"):
                for flags in (["--test", "fixture", "verify"], ["--verify-beta"]):
                    result = subprocess.run([root / "Probe.exe", mode, *flags], cwd=root, timeout=10)
                    self.assertEqual(result.returncode, 2)
            self.assertFalse((root / ".test").exists())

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

    @unittest.skipUnless(shutil.which("cmake"), "CMake required for SDK validation")
    def test_compiler_include_directory_contains_only_verified_headers(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)
            target = source / "includes"
            pins = {}
            for name in ("metahost.h", "mscoree.h"):
                path = source / name
                path.write_bytes(name.encode())
                pins[name] = {"sha256": candidate.digest(path), "url": "file:///unused"}
            (source / "unrelated.h").write_bytes(b"unexpected")
            script = source / "headers.cmake"
            script.write_text(
                'cmake_minimum_required(VERSION 3.21)\n'
                f'include("{candidate.ROOT.as_posix()}/dependencies/Fetch.cmake")\n'
                f'set(pins [=[{json.dumps(pins)}]=])\n'
                f'set(RNC_CACHE_DIR "{source.as_posix()}")\n'
                f'rnc_stage_netfx("{target.as_posix()}")\n', encoding="utf-8")
            cmd = ["cmake", "-P", script]
            subprocess.run(cmd, check=True)
            subprocess.run(cmd, check=True)  # Incremental configure.
            self.assertEqual({p.name: candidate.digest(p) for p in target.iterdir()},
                             {name: pin["sha256"] for name, pin in pins.items()})
            (target / "unrelated.h").touch()
            self.assertIn(b"Unexpected files", subprocess.run(cmd, capture_output=True).stderr)
            (target / "unrelated.h").unlink()
            (source / "mscoree.h").write_bytes(b"changed")
            self.assertIn(b"SHA-256 mismatch", subprocess.run(cmd, capture_output=True).stderr)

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
