"""Synthetic, independent release ZIPs. No user profile or installed game."""

from contextlib import redirect_stderr, redirect_stdout
from hashlib import sha256
import io
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile, ZipInfo

from mods.open_beta import patch as builder


BUILDING = "modloader/City & Roads/Chinatown Brick Corner/chinabuilds07.dff"
OLD = "modloader/City & Roads/retired.dff"
NAME = "Patch-Race-n-Chase-1.0-1.0.1.zip"


def release(path, files, raw=None, extra=None):
    if raw is None:
        raw = json.dumps({k: sha256(v).hexdigest() for k, v in files.items()}, indent=2).encode()
    with ZipFile(path, "w") as archive:
        archive.writestr(builder.INVENTORY, raw)
        for key, value in files.items():
            archive.writestr(key, value)
        if extra is not None:
            archive.writestr(extra, b"extra")
    return sha256(raw).hexdigest()


class PatchTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.previous = self.root / "previous.zip"
        self.target = self.root / "target.zip"
        self.out = self.root / "output"
        self.files = {k: k.encode() for k in builder.REQUIRED | {"re3.exe", "Demo.lnk", OLD}}
        self.source = release(self.previous, self.files)
        self.files.pop(OLD)
        self.files[BUILDING] = b"classic"
        self.files["engine/layout.gz"] = b"updated layout"
        self.destination = release(self.target, self.files)
        scan = patch.object(builder, "scan_defender")
        self.scan = scan.start()
        self.addCleanup(scan.stop)
        self.stdout = io.StringIO()

    def build(self, start="1.0", end="1.0.1", notes="Restore Chinatown."):
        with redirect_stdout(self.stdout):
            return builder.build(self.previous, self.target, self.out, start, end, notes)

    def test_bits_and_release_metadata(self):
        result = self.build()
        self.scan.assert_called_once()
        self.assertEqual(result, self.out / NAME)
        self.assertIn(f"{NAME}: {self.source} {self.destination}\nPatch notes: Restore Chinatown.",
                      self.stdout.getvalue())
        with ZipFile(result) as delta, ZipFile(self.target) as full:
            self.assertEqual(set(delta.namelist()), {
                "race-n-chase.ini", "GTA III Beta.lnk", "Demo.lnk", BUILDING, "engine/layout.gz", builder.INVENTORY})
            for name in delta.namelist():
                self.assertEqual(delta.read(name), full.read(name))
            self.assertNotIn(OLD, json.loads(delta.read(builder.INVENTORY)))
        with self.assertRaisesRegex(ValueError, "fresh output"):
            self.build()
        self.out = self.root / "rebuilt"
        self.assertEqual(self.build().read_bytes(), result.read_bytes())

    def test_revisions(self):
        self.assertEqual(self.build(end="1.0-R2").name, "Patch-Race-n-Chase-1.0-1.0-R2.zip")
        self.assertEqual(builder._version("1.0"), builder._version("1.0-R1"))
        self.assertLess(builder._version("1.0-R9"), builder._version("1.0-R10"))
        self.assertLess(builder._version("1.0-R10"), builder._version("1.1"))
        for end in ("1.0-R1", "1.0-R", "1.0-R0", "1.0-R02", "1.0-R2-R3", "1.0-RC2"):
            with self.assertRaises(ValueError):
                self.build(end=end)

    def test_release_candidates_sort_numerically_before_final(self):
        labels = ("1.0-R9", "1.0-R10", "1.1-RC1", "1.1-RC9", "1.1-RC10",
                  "1.1-RC999999", "1.1", "1.1-R2", "1.1.1-RC1")
        for start, end in zip(labels, labels[1:]):
            self.assertLess(builder._version(start), builder._version(end))
        self.assertEqual(builder._version("1.1.0.0-RC1"), builder._version("1.1-RC1"))
        with self.assertRaisesRegex(ValueError, "increase"):
            self.build("1.1", "1.1-RC1")
        result = self.cumulative({"1.0-R9": self.previous}, "1.1-RC1")
        self.assertEqual(result.name, "Update-Race-n-Chase-1.1-RC1.zip")
        with ZipFile(result) as update:
            self.assertIn("Remove-1.0-R9.txt", update.namelist())
            self.assertIn(b"Open Beta 1.1-RC1", update.read("Instructions.txt"))

    def test_final_update_replaces_candidate_label_and_map_without_the_player(self):
        version = "engine/resources/VERSION.txt"
        self.files[version] = b"Version: Open Beta 1.1\r\n"
        release(self.target, self.files)
        candidate = {**self.files, version: b"Version: Open Beta 1.1-RC1\r\n",
                     "engine/layout.gz": b"candidate layout", BUILDING: b"previous map"}
        release(self.previous, candidate)
        with ZipFile(self.cumulative({"1.1-RC1": self.previous}, "1.1")) as update:
            self.assertEqual(update.read("Remove-1.1-RC1.txt"), b"")
            for name in (version, "engine/layout.gz", BUILDING):
                self.assertEqual(update.read("Files/" + name), self.files[name])
            self.assertNotIn("Files/re3.exe", update.namelist())

    def test_invalid_candidate_labels(self):
        for label in ("1.1-RC", "1.1-RC0", "1.1-RC01", "1.1-RC1000000", "1.1-rc1",
                      "1.1-RC1-R1", "1.1-R1-RC1", "1.1-RC1\n", "1.01-RC1", "1.1-RC\u0661"):
            with self.subTest(label=label), self.assertRaises(ValueError):
                builder._version(label)

    def test_only_retired_file(self):
        release(self.previous, {**self.files, OLD: b"old"})
        with ZipFile(self.build()) as delta:
            self.assertNotIn(OLD, delta.namelist())
            self.assertNotIn(BUILDING, delta.namelist())
            self.assertNotIn(OLD, json.loads(delta.read(builder.INVENTORY)))

    def test_retired_vehicle_files_stay_out_of_delta_and_inventory(self):
        retired = {"modloader/Vehicle Dynamics/VehicleDynamics.ini": b"default",
                   "modloader/Vehicle Dynamics/VehicleDynamics.asi": b"old provider"}
        release(self.previous, {**self.files, **retired})
        with ZipFile(self.build()) as delta:
            self.assertTrue(retired.keys().isdisjoint(delta.namelist()))
            self.assertTrue(retired.keys().isdisjoint(json.loads(delta.read(builder.INVENTORY))))
            self.assertEqual(delta.read("race-n-chase.ini"), self.files["race-n-chase.ini"])

    def test_historical_target_still_supplies_clean_settings(self):
        settings = "modloader/Vehicle Dynamics/VehicleDynamics.ini"
        files = {**self.files, settings: b"default"}
        release(self.previous, {**files, OLD: b"old"})
        release(self.target, files)
        with ZipFile(self.build()) as delta:
            self.assertEqual(delta.read(settings), b"default")

    def test_changed_engine(self):
        self.files["re3.exe"] = b"new"
        release(self.target, self.files)
        with ZipFile(self.build()) as delta:
            self.assertEqual(delta.read("re3.exe"), b"new")

    def test_reject_incomplete_or_unverified_input(self):
        with ZipFile(self.target) as full:
            raw = full.read(builder.INVENTORY)
        for archive in (self.previous, self.target):
            with self.subTest(path=archive):
                release(archive, {**self.files, BUILDING: b"tampered"}, raw)
                with self.assertRaisesRegex(ValueError, "Incorrect digest"):
                    self.build()
                release(archive, self.files, extra="personal.txt")
                with self.assertRaisesRegex(ValueError, "complete player ZIP"):
                    self.build()
                release(archive, self.files, raw=b'{"re3.exe":"' + b"0"*64 + b'",' + raw[1:])
                with self.assertRaisesRegex(ValueError, "Duplicate inventory"):
                    self.build()
                release(archive, self.files)
        self.scan.assert_not_called()

    def test_reject_unsafe_paths_and_links(self):
        link = ZipInfo("linked")
        link.external_attr = 0o120777 << 16
        for key in ("../escape", "engine/AUX.txt", r"engine\..\escape", "nul", "x:secret", "RE3.EXE", link):
            with self.subTest(path=key):
                release(self.target, self.files, extra=key)
                with self.assertRaisesRegex(ValueError, "Unsafe|Duplicate|Linked"):
                    self.build()
        self.scan.assert_not_called()

    def test_no_downgrade_no_empty_or_invalid_patch(self):
        for start, end in [("1.0.1", "1.0"), ("1.0", "1.0.0"), ("1.0", "../escape")]:
            with self.assertRaises(ValueError):
                self.build(start, end)
        with self.assertRaises(ValueError):
            self.build(notes="first\nsecond")
        release(self.previous, self.files)
        with self.assertRaisesRegex(ValueError, "unchanged"):
            self.build()
        self.scan.assert_not_called()

    def test_scan_mutation_leaves_no_archive(self):
        self.scan.side_effect = lambda path: path.write_bytes(b"modified")
        with self.assertRaisesRegex(ValueError, "during Defender"):
            self.build()
        self.assertEqual(list(self.out.iterdir()), [])

    def cumulative(self, bases=None, target="1.0-R4"):
        with redirect_stdout(self.stdout):
            return builder.build_cumulative({"1.0": self.previous} if bases is None else bases,
                                            self.target, self.out, target, "Update Open Beta.")

    def test_one_archive_reconstructs_three_inventories(self):
        # R2 alone changed a mod, which reverted before R3. A diff from
        # either the oldest or the latest release alone would miss this file.
        mod = "modloader/Trainer/trainer-re3.dll"
        self.files[mod] = b"original"
        self.destination = release(self.target, self.files)
        self.source = release(self.previous, {**self.files, OLD: b"old", "engine/layout.gz": b"old layout"})
        versions = {
            "1.0": self.previous,
            "1.0-R2": self.root / "R2.zip",
            "1.0-R3": self.root / "R3.zip",
        }
        sources = {
            "1.0": self.source,
            "1.0-R2": release(versions["1.0-R2"], {**self.files, mod: b"R2 only",
                                                  "modloader/Retired/old.asi": b"R2 provider"}),
            "1.0-R3": release(versions["1.0-R3"], {**self.files, BUILDING: b"R3 only"}),
        }
        result = self.cumulative(versions)
        self.assertEqual(result.name, "Update-Race-n-Chase-1.0-R4.zip")
        self.scan.assert_called_once()
        with ZipFile(result) as patch:
            self.assertEqual(set(patch.namelist()), {
                "Instructions.txt", "Remove-1.0.txt", "Remove-1.0-R2.txt", "Remove-1.0-R3.txt",
                "Files/engine/manifest.json", "Files/" + mod, "Files/engine/layout.gz", "Files/" + BUILDING,
                "Defaults/race-n-chase.ini", "Defaults/Demo.lnk", "Defaults/GTA III Beta.lnk"})
            self.assertEqual(patch.read("Remove-1.0.txt"), OLD.encode() + b"\r\n")
            self.assertEqual(patch.read("Remove-1.0-R2.txt"), b"modloader/Retired/old.asi\r\n")
            self.assertEqual(patch.read("Remove-1.0-R3.txt"), b"")
            raw = patch.read("Files/" + builder.INVENTORY)
            self.assertEqual(sha256(raw).hexdigest(), self.destination)
            for label, path in versions.items():
                self.assertIn(f"{result.name}: {label} {sources[label]} {self.destination}\n",
                              self.stdout.getvalue())
                self.assertIn(sources[label].encode(), patch.read("Instructions.txt"))
                with ZipFile(path) as old:
                    manual = {name: old.read(name) for name in old.namelist()}
                for key in patch.read(f"Remove-{label}.txt").decode().splitlines():
                    manual.pop(key)
                for name in patch.namelist():
                    if name.startswith("Files/"):
                        manual[name[6:]] = patch.read(name)
                self.assertEqual(manual.pop(builder.INVENTORY), raw)
                self.assertEqual(manual, self.files)
        self.out = self.root / "again"
        self.assertEqual(result.read_bytes(), self.cumulative(dict(reversed(versions.items()))).read_bytes())

    def test_manual_copy_preserves_preferences_and_only_retires_owned_files(self):
        ini = "modloader/Vehicle Dynamics/VehicleDynamics.ini"
        plugin = "modloader/Vehicle Dynamics/VehicleDynamics.asi"
        release(self.previous, {**self.files, ini: b"default", plugin: b"old",
                                "Race'n'Chase.lnk": b"old", "race-n-chase.ini": b"previous"})
        with ZipFile(self.cumulative()) as patch:
            self.assertEqual(patch.read("Remove-1.0.txt").decode().splitlines(), [plugin])
            self.assertIn(ini, patch.read("Instructions.txt").decode())
            self.assertIn("Race'n'Chase.lnk", patch.read("Instructions.txt").decode())
            self.assertNotIn("Files/race-n-chase.ini", patch.namelist())
            self.assertNotIn("Files/re3.exe", patch.namelist())
            self.assertEqual(patch.read("Defaults/race-n-chase.ini"), self.files["race-n-chase.ini"])
            self.assertFalse(any(k.endswith((".exe", ".ps1", ".cmd", ".bat")) for k in patch.namelist()))
        release(self.target, {**self.files, ini: b"new default"})
        self.out = self.root / "historical"
        with ZipFile(self.cumulative()) as patch:
            self.assertEqual(patch.read("Defaults/" + ini), b"new default")
            self.assertNotIn("Files/" + ini, patch.namelist())

    def test_cumulative_rejects_bad_base_or_target(self):
        for bases in ({}, {"1.0": self.previous, "1.0-R1": self.previous},
                      {"1.0-R2": self.previous, "1.0-R3": self.previous},
                      {"1.0-R4": self.previous}, {"../1.0": self.previous}, {"1.0": self.target}):
            with self.subTest(bases=bases), self.assertRaises(ValueError):
                self.cumulative(bases)
        corrupt = self.root / "bad.zip"
        release(corrupt, self.files, extra="engine/extra")
        with self.assertRaisesRegex(ValueError, "complete player ZIP"):
            self.cumulative({"1.0": self.previous, "1.0-R2": corrupt})
        for unsafe in ("userfiles/classic/GTA3sf1.b", "Apply Update.exe", "engine/tool.exe",
                       "modloader/script.cmd", "modloader/../game", "engine/old\u2028fake.txt"):
            with self.subTest(unsafe=unsafe), self.assertRaises(ValueError):
                release(corrupt, {**self.files, unsafe: b"unexpected"})
                self.cumulative({"1.0": corrupt})
        release(self.target, {**self.files, OLD.upper().replace("MODLOADER", "modloader"): b"renamed"})
        with self.assertRaisesRegex(ValueError, "Case-only path"):
            self.cumulative()
        self.scan.assert_not_called()

    def test_cumulative_checks_scan_and_output(self):
        self.scan.side_effect = lambda path: path.write_bytes(b"modified")
        with self.assertRaisesRegex(ValueError, "during Defender"):
            self.cumulative()
        self.assertEqual(list(self.out.iterdir()), [])
        self.scan.side_effect = None
        self.cumulative()
        with self.assertRaisesRegex(ValueError, "fresh output"):
            self.cumulative()

    def test_manual_copy_rejects_directory_replacement(self):
        for key in ("engine/layout.gz/child", "engine/manifest.json/child", OLD + "/child"):
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, "directory"):
                release(self.target, {**self.files, key: b"nested"})
                self.cumulative()
        self.scan.assert_not_called()

    def test_player_rename_in_automatic_patch_only(self):
        self.files["rnc.exe"] = self.files.pop("re3.exe")
        release(self.target, self.files)
        with ZipFile(self.build()) as delta:
            self.assertIn("rnc.exe", delta.namelist())
            self.assertNotIn("re3.exe", delta.namelist())
        with self.assertRaisesRegex(ValueError, "Updater"):
            self.cumulative()
        release(self.target, {**self.files, "re3.exe": b"stale"})
        with self.assertRaisesRegex(ValueError, "complete player"):
            self.build()

    def test_cumulative_never_ships_an_executable(self):
        release(self.target, {**self.files, "re3.exe": b"changed player"})
        with self.assertRaisesRegex(ValueError, "Updater"):
            self.cumulative()
        release(self.target, {**self.files, "engine/Apply Update.exe": b"extra executable"})
        with self.assertRaisesRegex(ValueError, "Unexpected manual"):
            self.cumulative()
        self.scan.assert_not_called()

    def test_cumulative_cli_and_legacy_syntax(self):
        base = ["--base", f"1.0={self.previous}"]
        common = [str(self.target), str(self.out), "--to-version", "1.0-R4"]
        with redirect_stdout(self.stdout), redirect_stderr(self.stdout):
            with self.assertRaises(SystemExit):
                builder.main(common + base + base)
            self.assertEqual(builder.main(common + base).name, "Update-Race-n-Chase-1.0-R4.zip")
            old = builder.main([str(self.previous), *common, "--from-version", "1.0"])
            self.assertEqual(old.name, "Patch-Race-n-Chase-1.0-1.0-R4.zip")
