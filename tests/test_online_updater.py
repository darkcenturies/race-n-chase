"""Exercise the actual GitHub updater against local fixture responses only."""
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import zipfile

from tools.collection.build import scan_defender

if __package__:
    from .test_update_engine import CSC, ROOT, digest, fixture
else:
    from test_update_engine import CSC, ROOT, digest, fixture

REPO = "darkcenturies/race-n-chase"
ASSETS = f"https://api.github.com/repos/{REPO}/releases/assets/"
PREFIX = "Race-n-Chase-Open-Beta-Win64"
CLI = r'''
using System;
using System.IO;
using RaceNChase.Updater;

class OnlineProbe {
    static int Main(string[] args) {
        try {
            if (args[2] == "inventory") {
                Console.WriteLine(UpdateEngine.MatchesInventory(Path.GetFullPath("existing"), args[0]));
                return 0;
            }
            if (args[2] == "compare") {
                Console.WriteLine(UpdateEngine.MatchesRelease(Path.GetFullPath("existing"), args[0]));
                return 0;
            }
            Release release = GitHubReleases.Select(File.ReadAllText(args[0]), bool.Parse(args[1]));
            if (release == null) return 0;
            Console.WriteLine(release.Tag);
            Console.WriteLine(release.Page);
            Console.WriteLine(release.Size);
            if (args[2] == "recovery") {
                foreach (var patch in release.Available)
                    if (patch.DirectRecovery) Console.WriteLine(patch.File.name);
                return 0;
            }
            if (args[2] == "patch") {
                string root = Path.GetFullPath("existing"), folder = Path.GetFullPath("download");
                GitHubReleases.PlanUpdate(release, root);
                Console.WriteLine("parts=" + release.Route.Length);
                if (release.Route.Length == 0) return 0;
                GitHubReleases.Prepare(release, root, folder, delegate {}, (id, output) => {
                    using (var stream = File.OpenRead(Path.Combine("responses", id.ToString())))
                        stream.CopyTo(output);
                });
                UpdateEngine.Inspect(root, Path.Combine(folder, release.Zip), null);
                return 0;
            }
            if (bool.Parse(args[2])) {
                int previous = -1;
                GitHubReleases.Download(release, Path.GetFullPath("download"), (label, value) => {
                    if (value < 0 || value < previous || value > 100 || String.IsNullOrWhiteSpace(label))
                        throw new Exception("Invalid download progress");
                    previous = value;
                }, (id, output) => {
                    using (var stream = File.OpenRead(Path.Combine("responses", id.ToString())))
                        stream.CopyTo(output);
                });
                if (previous != 100) return 7;
                Console.WriteLine("downloaded");
                var zip = Directory.GetFiles(Path.GetFullPath("download"), "*.zip");
                if (zip.Length != 1) return 8;
                var plan = UpdateEngine.Inspect(Path.GetFullPath("existing"), zip[0], null);
                Console.WriteLine(plan.PackageHash);
            }
            return 0;
        } catch(Exception e) {
            Console.Error.WriteLine(e);
            return 2;
        }
    }
}
'''


def bundle(suffix=""):
    """Build the same ZIP, checksum and per-file manifest as the local installer tests."""
    files = fixture()
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as z:
        for path, data in files.items():
            z.writestr(path, data)
    zip_bytes = buf.getvalue()
    base = PREFIX + suffix
    return {
        base + ".zip": zip_bytes,
        base + ".zip.sha256": f"{digest(zip_bytes)}  {base}.zip\n".encode(),
        base + ".manifest.json": json.dumps({k: digest(v) for k, v in files.items()}).encode(),
    }


def release(day, payloads, preview=False, draft=False):
    tag = f"v1.{day}"
    assets = []
    for asset_id, (name, data) in enumerate(payloads.items(), start=day * 100 + 1):
        assets.append({
            "name": name, "id": asset_id, "url": ASSETS + str(asset_id),
            "browser_download_url": f"https://github.com/{REPO}/releases/download/{tag}/{name}",
            "state": "uploaded", "size": len(data), "digest": "sha256:" + digest(data),
        })
    return {
        "id": day, "tag_name": tag, "html_url": f"https://github.com/{REPO}/releases/tag/{tag}",
        "published_at": f"2026-12-{day:02d}T12:00:00Z", "draft": draft, "prerelease": preview, "assets": assets,
    }


@unittest.skipUnless(os.name == "nt" and CSC.is_file(), "Requires Windows .NET Framework")
class OnlineUpdaterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.folder = Path(temp.name)
        cls.app = cls.folder / "online-probe.exe"
        (cls.folder / "OnlineProbe.cs").write_text(CLI, encoding="utf-8")
        src = ROOT / "updater"
        subprocess.run([CSC, "/nologo", "/target:exe", "/platform:x64",
                        "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll",
                        "/r:System.Web.Extensions.dll", "/r:System.Xml.Linq.dll",
                        "/out:online-probe.exe", src / "UpdateEngine.cs", src / "GitHubReleases.cs", "OnlineProbe.cs"],
                       check=True, cwd=cls.folder, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.folder)

    def setUp(self):
        tree = tempfile.TemporaryDirectory(dir=self.folder)
        self.addCleanup(tree.cleanup)
        self.root = Path(tree.name)
        self.files = bundle()
        self.stable = release(4, self.files)

    def probe(self, responses, previews=False, failure=False, download=False):
        api = self.root / "releases.json"
        api.write_text(json.dumps(responses), encoding="utf-8")
        result = subprocess.run([self.app, api, str(previews), str(download)], cwd=self.root, capture_output=True,
                                text=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
        self.assertEqual(result.returncode, 2 if failure else 0, result.stdout + result.stderr)
        if failure:
            expected = "InvalidDataException" if failure is True else failure
            self.assertIn("System.IO." + expected, result.stderr)
        return result.stdout.splitlines()

    def test_compare_detects_repack_and_engine_changes_without_resetting_preferences(self):
        manifest = self.root / "release.manifest.json"
        existing = self.root / "existing"
        files = fixture()
        settings = "modloader/Vehicle Dynamics/VehicleDynamics.ini"
        files[settings] = b"defaults"
        manifest.write_text(json.dumps({key: digest(value) for key, value in files.items()}))
        for path, data in files.items():
            dest = existing / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        (existing / "race-n-chase.ini").write_bytes(b"personal settings")
        (existing / settings).write_bytes(b"custom handling")

        def matches():
            output = subprocess.check_output([self.app, manifest, "False", "compare"], cwd=self.root,
                                             creationflags=subprocess.CREATE_NO_WINDOW, timeout=60)
            return output.strip() == b"True"

        self.assertTrue(matches())
        (existing / settings).unlink()
        self.assertFalse(matches())
        (existing / settings).write_bytes(b"custom handling")
        for path in ("modloader/City/Building.dff", "re3.exe", "engine/layout.gz"):
            (existing / path).write_bytes(b"previous")
            self.assertFalse(matches(), path)
            (existing / path).write_bytes(files[path])
        self.assertTrue(matches())

    def test_select_latest_complete_package_by_publication_time(self):
        preview = release(6, bundle("-v1.6"), preview=True)
        draft = release(8, self.files, draft=True)
        source = release(7, {"Source.zip": b"source"})
        old = release(2, self.files)
        choices = [old, preview, self.stable, source, draft]
        for include, chosen in [(False, self.stable), (True, preview)]:
            with self.subTest(previews=include):
                self.assertEqual(self.probe(choices, include),
                                 [chosen["tag_name"], chosen["html_url"], str(chosen["assets"][0]["size"])])
        self.assertEqual(self.probe([source, draft, preview]), [])
        self.assertEqual(self.probe([]), [])

    def test_incomplete_latest_release_cannot_fall_back_to_an_older_build(self):
        for suffix in (".zip", ".zip.sha256", ".manifest.json"):
            with self.subTest(missing=suffix):
                incomplete = release(5, self.files)
                incomplete["assets"] = [a for a in incomplete["assets"] if not a["name"].endswith(suffix)]
                self.probe([self.stable, incomplete], failure=True)
        for override in ({"state": "starter"}, {"size": 0}, {"size": -1}):
            with self.subTest(asset=override):
                incomplete = release(5, self.files)
                incomplete["assets"][1].update(override)
                self.probe([incomplete, self.stable], failure=True)

    def test_ambiguous_bundle_and_mismatched_sidecar(self):
        two_versions = release(5, {**self.files, **bundle("-v1.5")})
        self.probe([two_versions], failure=True)
        mixed = release(5, self.files)
        mixed["assets"][2]["name"] = PREFIX + "-v1.4.manifest.json"
        self.probe([mixed], failure=True)
        duplicate = release(5, self.files)
        extra = dict(duplicate["assets"][1], id=510, url=ASSETS + "510")
        extra["name"] = extra["name"].upper()
        duplicate["assets"].append(extra)
        self.probe([duplicate], failure=True)

    def test_require_the_project_api_and_positive_asset_ids(self):
        for changed in ({"id": 0, "url": ASSETS + "0"}, {"id": -1, "url": ASSETS + "-1"},
                        {"id": 502, "url": ASSETS + "502"}, {"url": ASSETS + "999"},
                        {"url": ASSETS.replace(REPO, "other/fork") + "501"},
                        {"url": "https://example.org/untrusted"}):
            with self.subTest(changed=changed):
                invalid = release(5, self.files)
                invalid["assets"][0].update(changed)
                self.probe([invalid], failure=True)

    def test_asset_size_limits(self):
        for index, excess in enumerate([(8 << 30) + 1, 2049, (16 << 20) + 1]):
            with self.subTest(asset=index):
                invalid = release(5, self.files)
                invalid["assets"][index]["size"] = excess
                self.probe([invalid], failure=True)

    def test_download_refuses_nonempty_folder_before_fetching(self):
        output = self.root / "download"
        output.mkdir()
        (output / "mine.txt").write_text("mine")
        self.probe([self.stable], download=True, failure="IOException")
        self.assertEqual({p.name: p.read_bytes() for p in output.iterdir()}, {"mine.txt": b"mine"})

    def download(self, item, data, failure=False):
        responses = self.root / "responses"
        responses.mkdir(exist_ok=True)
        for asset in item["assets"]:
            (responses / str(asset["id"])).write_bytes(data[asset["name"]])
        output = self.root / "download"
        output.mkdir()
        lines = self.probe([item], download=True, failure=failure)
        if failure:
            # The download itself must reject the response before the installer examines it.
            self.assertNotIn("downloaded", lines)
        else:
            package = next(name for name in data if name.endswith(".zip"))
            self.assertEqual(lines[-2:], ["downloaded", digest(data[package])])
            self.assertEqual({p.name: p.read_bytes() for p in output.iterdir()}, data)

    def installed_fixture(self):
        existing = self.root / "existing"
        (existing / "engine").mkdir(parents=True)
        (existing / "modloader").mkdir()
        files = fixture()
        for key in ("re3.exe", "engine/layout.gz"):
            (existing / key).write_bytes(files[key])

    def compact(self):
        files = fixture()
        inventory = json.dumps({name: digest(data) for name, data in files.items()}).encode()
        files["engine/manifest.json"] = inventory
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as z:
            for name, data in files.items():
                z.writestr(name, data)
        data = {PREFIX + ".zip": buf.getvalue(), "Race-n-Chase-Updater.exe": b"updater"}
        item = release(9, data)
        item["body"] = "Open Beta\r\nManifest SHA-256: " + digest(inventory) + "\r\n"
        return item, data, files

    def test_withdrawn_bases_require_a_pinned_direct_patch(self):
        bases = {
            "1.0": "edefabcd9ac10439c3060c6751dafb8838b2c3b45951a73241b2e2fe1dbd217d",
            "1.0-R2": "13340952a1ad4cab2343e38ef1cfd917b2b3c556bde095b06447402bd3667a4e",
        }
        target = digest(b"new inventory")
        payload = {PREFIX + ".zip": bytes(16000)}
        lines = [f"Manifest SHA-256: {target}"]
        for version, source in bases.items():
            name = f"Patch-Race-n-Chase-{version}-1.0-R3.zip"
            payload[name] = version.encode()
            lines.append(f"{name}: {source} {target}")
        item = release(4, payload)
        item["tag_name"] = "open-beta-win64-1.0-R3"
        item["body"] = "\r\n".join(lines)
        def direct(*items):
            return self.probe(items, previews=True, download="recovery")[3:]
        first, second = list(payload)[1:]
        self.assertEqual(direct(item), [first, second])
        self.assertEqual(direct(dict(item, assets=item["assets"][:1])), [])
        self.assertEqual(direct(dict(item, prerelease=True)), [])
        self.assertEqual(direct(dict(item, tag_name="open-beta-win64-1.0-R4")), [])
        self.assertEqual(direct(item, self.compact()[0]), [])
        for old, new in ((bases["1.0"], "0" * 64), (bases["1.0"], bases["1.0-R2"]),
                         (lines[1], lines[1].replace(target, "1" * 64))):
            self.assertEqual(direct(dict(item, body=item["body"].replace(old, new))), [second])
        for invalid in ({"state": "new"}, {"digest": None}, {"size": 0}, {"url": ASSETS + "99"}):
            assets = item["assets"].copy()
            assets[1] = dict(assets[1], **invalid)
            self.assertEqual(direct(dict(item, assets=assets)), [second])

    def test_incremental_chain_and_fallback(self):
        existing = self.root / "existing"
        (self.root / "responses").mkdir()
        folder = self.root / "download"
        folder.mkdir()
        files = fixture()
        items = []
        previous = None
        for day in (1, 2, 3):
            key = "credits.txt" if day == 2 else "Read Me.txt"
            files[key] = str(day).encode()
            inventory = json.dumps({k: digest(v) for k, v in files.items()}).encode()
            target = digest(inventory)
            payload = {PREFIX + ".zip": bytes(16000)}
            item = release(day, payload)
            body = "Manifest SHA-256: " + target
            if previous:
                patch = ("Patch-Race-n-Chase-1.0-1.0-R2.zip" if day == 2 else
                         "Patch-Race-n-Chase-1.0-R2-1.0-R3.zip")
                stream = io.BytesIO()
                with zipfile.ZipFile(stream, "w", zipfile.ZIP_DEFLATED) as z:
                    z.writestr(key, files[key])
                    z.writestr("engine/manifest.json", inventory)
                payload[patch] = stream.getvalue()
                (self.root / "responses" / str(100 * day + 2)).write_bytes(payload[patch])
                item = release(day, payload)
                body += f"\n{patch}: {previous} {target}"
            else:
                for k, v in {**files, "engine/manifest.json": inventory}.items():
                    dest = existing / k
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    dest.write_bytes(v)
            previous = target
            item["body"] = body
            items.append(item)
        self.assertIn("parts=0", self.probe(items[1:], download="patch"))
        self.assertIn("parts=0", self.probe(items[::2], download="patch"))
        self.assertIn("parts=2", self.probe(items, download="patch"))
        with zipfile.ZipFile(folder / (PREFIX + ".zip")) as result:
            for k, v in files.items():
                self.assertEqual(result.read(k), v)
        for f in folder.iterdir():
            f.unlink()
        (self.root / "responses/302").write_bytes(bytes(len(payload[patch])))
        self.probe(items, failure=True, download="patch")
        self.assertEqual((existing / "Read Me.txt").read_bytes(), b"1")

    def test_two_downloads_and_local_inventory_check(self):
        item, data, files = self.compact()
        self.installed_fixture()
        for name, payload in files.items():
            dest = self.root / "existing" / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(payload)
        def matches():
            return subprocess.check_output([self.app, digest(files["engine/manifest.json"]), "False", "inventory"],
                                           cwd=self.root, text=True, creationflags=subprocess.CREATE_NO_WINDOW).strip()
        self.assertEqual(matches(), "True")
        (self.root / "existing/re3.exe").write_bytes(b"older")
        self.assertEqual(matches(), "False")
        (self.root / "existing/re3.exe").write_bytes(files["re3.exe"])
        (self.root / "responses").mkdir()
        (self.root / "responses/901").write_bytes(data[PREFIX + ".zip"])
        folder = self.root / "download"
        folder.mkdir()
        lines = self.probe([item], download=True)
        self.assertEqual(lines[-2:], ["downloaded", digest(data[PREFIX + ".zip"])])
        self.assertEqual(json.loads((folder / (PREFIX + ".manifest.json")).read_bytes()),
                         {k: digest(v) for k, v in files.items()})
        self.assertFalse((folder / "Race-n-Chase-Updater.exe").exists())

    def test_embedded_inventory_requires_both_digests(self):
        item, data, _ = self.compact()
        item["assets"][0].pop("digest")
        self.probe([item], failure=True)
        item, data, _ = self.compact()
        item["body"] = ""
        self.probe([item], failure=True)
        item["body"] = "Manifest SHA-256: " + "1" * 64
        self.download(item, data, failure=True)

    def test_download_by_id_then_inspect_the_bundle(self):
        self.installed_fixture()
        self.stable["html_url"] = "https://example.org/untrusted"
        self.stable["tag_name"] = "v1.4/hotfix"
        for asset in self.stable["assets"]:
            del asset["url"]
            asset["browser_download_url"] = "https://example.org/untrusted"
            asset["id"] += 5_000_000_000
        self.assertEqual(self.probe([self.stable])[1], f"https://github.com/{REPO}/releases/tag/v1.4%2Fhotfix")
        self.download(self.stable, self.files)

    def test_versioned_download_without_github_digests(self):
        self.installed_fixture()
        data = bundle("-v1.5")
        item = release(5, data)
        for asset in item["assets"]:
            del asset["digest"]
        self.download(item, data)

    def test_download_rejects_short_response_even_with_correct_hashes(self):
        self.stable["assets"][0]["size"] += 1
        self.download(self.stable, self.files, failure=True)

    def test_download_rejects_oversized_response_even_with_correct_hashes(self):
        self.stable["assets"][0]["size"] -= 1
        self.download(self.stable, self.files, failure=True)

    def test_download_rejects_github_digest_mismatch(self):
        self.stable["assets"][2]["digest"] = "sha256:" + "0" * 64
        self.download(self.stable, self.files, failure=True)

    def test_download_rejects_wrong_checksum_without_github_digests(self):
        name = PREFIX + ".zip.sha256"
        self.files[name] = b"0" * 64 + self.files[name][64:]
        for asset in self.stable["assets"]:
            del asset["digest"]
        self.download(self.stable, self.files, failure=True)
