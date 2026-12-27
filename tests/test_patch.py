"""Synthetic, independent release ZIPs. No user profile or installed game."""

from contextlib import redirect_stdout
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
        self.files = {k: k.encode() for k in builder.REQUIRED | {"Demo.lnk", OLD}}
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
