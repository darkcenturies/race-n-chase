"""Exercise the actual GitHub updater against local fixture responses only."""
import gzip
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import zipfile

from tools.open_beta.build import scan_defender

if __package__:
    from .test_update_engine import CSC, ROOT, LEGACY_SETTINGS, digest, fixture, rename_player
else:
    from test_update_engine import CSC, ROOT, LEGACY_SETTINGS, digest, fixture, rename_player

REPO = "darkcenturies/race-n-chase"
ASSETS = f"https://api.github.com/repos/{REPO}/releases/assets/"
PREFIX = "Race-n-Chase-Open-Beta-Win64"
TAG = "open-beta-win64-"
WITHDRAWN = {
    "1.0": "edefabcd9ac10439c3060c6751dafb8838b2c3b45951a73241b2e2fe1dbd217d",
    "1.0-R2": "13340952a1ad4cab2343e38ef1cfd917b2b3c556bde095b06447402bd3667a4e",
}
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
            if (args[2] == "hint") {
                Console.WriteLine(release.CandidateAvailable);
                return 0;
            }
            if (args[2] == "self") {
                Console.WriteLine(release.Updater == null ? "none" :
                    release.UpdaterVersion.ToString() + " " + release.Updater.id);
                return 0;
            }
            if (args[2] == "recovery") {
                foreach (var patch in release.Available)
                    if (patch.DirectRecovery) Console.WriteLine(patch.File.name);
                return 0;
            }
            if (args[2] == "version") {
                var order = GitHubReleases.CompareInventory(release, args[3]);
                Console.WriteLine(order.HasValue ? order.Value.ToString() : "unknown");
                return 0;
            }
            if (args[2] == "receipt") {
                var dev = DevelopmentBuild.Detect(Path.GetFullPath("existing"), release);
                Console.WriteLine(dev == null ? "unknown" : dev.Label + " " + dev.Plan(release));
                Console.WriteLine(release.BaseHash ?? "none");
                return 0;
            }
            if (args[2] == "development") {
                Console.WriteLine(GitHubReleases.IsNewerStable(release, args[3]));
                Console.WriteLine(GitHubReleases.SupersedesDevelopment(release, args[3], args[4], args[5]));
                Console.WriteLine(GitHubReleases.IsPublishedInventory(release, args[5]));
                Console.WriteLine(GitHubReleases.IsPublishedInventory(null, args[5]));
                return 0;
            }
            if (args[2] == "patch" || args[2] == "apply" || args[2] == "plan" || args[2] == "order") {
                string root = Path.GetFullPath("existing"), folder = Path.GetFullPath("download");
                GitHubReleases.PlanUpdate(release, root);
                Console.WriteLine("parts=" + release.Route.Length);
                Console.WriteLine("base=" + (release.BaseHash ?? "none"));
                if (args[2] == "order") {
                    Console.WriteLine("newer=" + release.InstalledNewer);
                    return 0;
                }
                if (args[2] == "plan" || (args[2] == "patch" && release.Route.Length == 0)) return 0;
                GitHubReleases.Prepare(release, root, folder, delegate {}, (id, output) => {
                    using (var stream = File.OpenRead(Path.Combine("responses", id.ToString())))
                        stream.CopyTo(output);
                });
                var plan = UpdateEngine.Inspect(root, Path.Combine(folder, release.Zip), null);
                if (args[2] == "apply") UpdateEngine.InstallInPlace(plan, null, release.BaseHash);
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
        # Exercise reviewed inventories directly. Installation fixtures use
        # synthetic feed history and the same unmodified production sources.
        subprocess.run([CSC, "/nologo", "/target:exe", "/platform:x64",
                        "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll",
                        "/r:System.Web.Extensions.dll", "/r:System.Xml.Linq.dll",
                        "/out:" + cls.app.name, src / "UpdateEngine.cs", src / "GitHubReleases.cs",
                        src / "DevelopmentBuild.cs", "OnlineProbe.cs"],
                       check=True, cwd=cls.folder, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.folder)

    def setUp(self):
        tree = tempfile.TemporaryDirectory(dir=self.folder)
        self.addCleanup(tree.cleanup)
        self.root = Path(tree.name)
        self.files = bundle()
        self.stable = release(4, self.files)

    def probe(self, responses, previews=False, failure=False, download=False, extra=()):
        api = self.root / "releases.json"
        api.write_text(json.dumps(responses), encoding="utf-8")
        result = subprocess.run([self.app, api, str(previews), str(download), *extra], cwd=self.root, capture_output=True,
                                text=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
        self.assertEqual(result.returncode, 2 if failure else 0, result.stdout + result.stderr)
        if failure:
            expected = "InvalidDataException" if failure is True else failure
            self.assertIn("System.IO." + expected, result.stderr)
        return result.stdout.splitlines()

    def test_updater_asset_requires_unique_stable_release_metadata(self):
        def row():
            data = release(4, {**self.files, "Race-n-Chase-Updater.exe": b"updater"})
            data.update(tag_name="open-beta-win64-1.0-R4", body="Updater version: 1.0.4.0\r\n")
            return data

        def selected(data):
            return self.probe([data], previews=True, download="self")[-1]

        self.assertEqual(selected(row()), "1.0.4.0 404")
        self.assertEqual(self.probe([dict(row(), prerelease=True)], previews=True, download="self"), [])
        for overrides in ({"body": ""}, {"body": row()["body"] * 2},
                          {"body": "Updater version: 1.0"}, {"tag_name": "other"}):
            self.assertEqual(selected({**row(), **overrides}), "none")
        for changes in ({"url": "https://example.org/update"}, {"digest": None}, {"size": 0},
                        {"id": 401}, {"state": "new"}, {"size": 17 << 20}):
            data = row()
            data["assets"][-1].update(changes)
            self.assertEqual(selected(data), "none")
        data = row()
        data["assets"].append(dict(data["assets"][-1], id=405))
        self.assertEqual(selected(data), "none")

    def test_compare_detects_repack_and_engine_changes_without_resetting_preferences(self):
        manifest = self.root / "release.manifest.json"
        existing = self.root / "existing"
        files = fixture(legacy=True)
        manifest.write_text(json.dumps({key: digest(value) for key, value in files.items()}))
        for path, data in files.items():
            dest = existing / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
        (existing / "race-n-chase.ini").write_bytes(b"personal settings")
        (existing / LEGACY_SETTINGS).write_bytes(b"custom handling")

        def matches():
            output = subprocess.check_output([self.app, manifest, "False", "compare"], cwd=self.root,
                                             creationflags=subprocess.CREATE_NO_WINDOW, timeout=60)
            return output.strip() == b"True"

        self.assertTrue(matches())
        (existing / LEGACY_SETTINGS).unlink()
        self.assertFalse(matches())
        (existing / LEGACY_SETTINGS).write_bytes(b"custom handling")
        for path in ("modloader/City/Building.dff", "re3.exe", "engine/layout.gz"):
            (existing / path).write_bytes(b"previous")
            self.assertFalse(matches(), path)
            (existing / path).write_bytes(files[path])
        self.assertTrue(matches())

    def test_select_latest_complete_package_by_publication_time(self):
        preview = self.candidate()[0]
        draft = release(8, self.files, draft=True)
        source = release(7, {"Source.zip": b"source"})
        old = release(2, self.files)
        tag = TAG + "1.0-R9"
        stable = dict(self.stable, tag_name=tag, html_url=f"https://github.com/{REPO}/releases/tag/{tag}")
        choices = [old, preview, stable, source, draft]
        for include, chosen in [(False, stable), (True, preview)]:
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

    def compact(self, player=None, renamed=False):
        files = fixture()
        if player is not None:
            layout = gzip.decompress(files["engine/layout.gz"])
            layout = layout.replace(digest(files["re3.exe"]).encode(), digest(player).encode())
            files.update({"re3.exe": player, "engine/layout.gz": gzip.compress(layout, mtime=0)})
        if renamed:
            rename_player(files)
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

    def candidate(self, label="1.1-RC1"):
        row, payloads, files = self.compact(player=label.encode())
        row.update(tag_name=TAG + label, prerelease=True,
                   html_url=f"https://github.com/{REPO}/releases/tag/{TAG}{label}")
        row["body"] += "Updater version: 1.1.0.1\r\n"
        return row, payloads, files

    def test_candidate_requires_opt_in_strict_channel_and_verified_asset(self):
        rc, _, _ = self.candidate()
        self.assertEqual(self.probe([rc]), [])
        self.assertEqual(self.probe([rc], previews=True, download="self")[-1], "none")
        for label in ("1.1", "1.1-R1", "01.1-RC1", "1.1-rc1", "1.1-RC", "1.1-RC0",
                      "1.1-RC01", "1.1-RC1000000", "1.1-RC1-R2", "1.1-RC1\n"):
            self.assertEqual(self.probe([dict(rc, tag_name=TAG + label)], previews=True), [], label)
        for malformed in (dict(rc, draft=True), dict(rc, prerelease=False), dict(rc, tag_name="v1.1-RC1")):
            self.assertEqual(self.probe([malformed], previews=True), [])
            self.assertEqual(self.probe([malformed]), [])
        for key in ("url", "digest"):
            assets = [dict(rc["assets"][0], **{key: None}), rc["assets"][1]]
            self.probe([dict(rc, assets=assets)], previews=True, failure=True)
        self.probe([dict(rc, body="")], previews=True, failure=True)
        self.probe([dict(rc, assets=self.stable["assets"])], previews=True, failure=True)

    def test_candidate_in_place_rollback_guard_and_final_promotion(self):
        rc, payloads, target = self.candidate()
        row, _, old = self.compact(player=b"R9")
        r9 = dict(row, tag_name=TAG + "1.0-R9", published_at=release(8, {})["published_at"])
        personal = {"userfiles/story/GTA3sf1.b": b"story", "modloader/Loose/Car.txd": b"custom"}
        root = self.stage_install({**old, **personal}, payloads[PREFIX + ".zip"], asset=901)
        feed = [r9, rc]
        self.assertEqual(self.probe(feed, download="hint")[::3], [r9["tag_name"], "True"])
        self.assertEqual(self.probe(feed, previews=True, download="apply")[3:],
                         ["parts=0", "base=" + digest(old["engine/manifest.json"])])
        for path, data in {**target, **personal}.items():
            self.assertEqual((root / path).read_bytes(), data, path)
        self.assertEqual(self.probe(feed, download="order")[4:], ["base=none", "newer=True"])
        self.assertEqual(self.probe([r9], download="order")[4], "base=none")
        rc2 = self.candidate("1.1-RC2")[0]
        final = dict(self.compact(player=b"final")[0], tag_name=TAG + "1.1")
        expected = "base=" + digest(target["engine/manifest.json"])
        self.assertEqual(self.probe([rc2, *feed], previews=True, download="plan")[4], expected)
        for opt_in in (False, True):
            output = self.probe([rc, final, r9], previews=opt_in, download="plan")
            self.assertEqual((output[0], output[4]), (final["tag_name"], expected))
        (root / "re3.exe").write_bytes(b"edited")
        self.assertEqual(self.probe([rc, final], download="plan")[4], "base=none")

    def test_kalcor_updater_label_keeps_the_legacy_reader_line(self):
        item, _, _ = self.compact()
        item["tag_name"] = "open-beta-win64-1.0-R10"
        body = item["body"]
        for label, machine in (("1.1", "1.1.0.1"), ("1.1-R2", "1.1.0.2")):
            item["body"] = body + f"Race'n'Chase Updater {label}\r\n<!--\r\nUpdater version: {machine}\r\n-->\r\n"
            self.assertEqual(self.probe([item], download="self")[-1], machine + " 902")

    def test_direct_recovery_patch_requires_a_pinned_withdrawn_base(self):
        bases = WITHDRAWN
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

    def test_cumulative_withdrawn_bases_must_match_known_pins(self):
        source, second = WITHDRAWN.values()
        patch = "Update-Race-n-Chase-1.0-R4.zip"
        target = digest(b"R4")
        item = release(4, {PREFIX + ".zip": bytes(16000), patch: b"patch"})
        item["tag_name"] = "open-beta-win64-1.0-R4"
        item["body"] = (f"Manifest SHA-256: {target}\r\n{patch}: 1.0 {source} {target}\r\n"
                        f"{patch}: 1.0-R2 {second} {target}")
        def direct(row):
            return self.probe([row], previews=True, download="recovery")[3:]
        self.assertEqual(direct(item), [patch, patch])
        self.assertEqual(direct(dict(item, body=item["body"].replace(source, "0" * 64))), [patch])
        self.assertEqual(direct(dict(item, body=item["body"].replace(source, second))), [])
        self.assertEqual(direct(dict(item, tag_name="open-beta-win64-1.0-R5")), [])
        self.assertEqual(direct(dict(item, prerelease=True)), [])

    @staticmethod
    def cumulative(changes=None):
        def inventory(files):
            return json.dumps({k: digest(v) for k, v in files.items()}).encode()
        name = "Update-Race-n-Chase-1.0-R4.zip"
        manifest = "engine/manifest.json"
        target = {**fixture(), "Read Me.txt": b"R4", "credits.txt": b"R3"}
        target[manifest] = inventory(target)
        end = digest(target[manifest])
        lines = ["Manifest SHA-256: " + end]
        content = {"Instructions.txt": b"Manual steps only"}
        bases, releases = {}, []
        for day, version in enumerate(("1.0", "1.0-R2", "1.0-R3"), 1):
            old = {**fixture(), "Read Me.txt": version.encode(), "modloader/City/Old.dff": b"old"}
            if day > 1:
                old["credits.txt"] = target["credits.txt"]
            old[manifest] = inventory(old)
            bases[version] = old
            start = digest(old[manifest])
            row = release(day, {PREFIX + ".zip": bytes(16000)})
            row["tag_name"] = "open-beta-win64-" + version
            row["body"] = "Manifest SHA-256: " + start
            releases.append(row)
            lines.append(f"{name}: {version} {start} {end}")
            # Deliberately bogus manual instructions must never affect automated removals.
            content[f"Remove-{version}.txt"] = b"userfiles/story/GTA3sf1.b\r\n"
        for path, data in target.items():
            if path == "race-n-chase.ini" or path.endswith(".lnk"):
                content["Defaults/" + path] = data
            elif any(base.get(path) != data for base in bases.values()):
                content["Files/" + path] = data
        if changes:
            changes(content)
        stream = io.BytesIO()
        with zipfile.ZipFile(stream, "w", zipfile.ZIP_DEFLATED) as z:
            for path, data in content.items():
                z.writestr(path, data)
        payload = stream.getvalue()
        row = release(4, {PREFIX + ".zip": bytes(16000), name: payload})
        row["tag_name"] = "open-beta-win64-1.0-R4"
        row["body"] = "\n".join(lines)
        releases.append(row)
        return bases, target, releases, payload

    def stage_install(self, old, payload, asset=402):
        root = self.root / "existing"
        (self.root / "responses").mkdir()
        (self.root / "download").mkdir()
        (self.root / "responses" / str(asset)).write_bytes(payload)
        for key, data in old.items():
            path = root / key
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        return root

    def test_11_to_r2_recognizes_the_updater_and_migrates_via_windows_zip(self):
        source, data, old = self.compact()
        history = dict(release(8, data), tag_name=TAG + "1.1", body=source["body"])
        latest, payloads, target = self.compact(player=b"next player", renamed=True)
        latest["tag_name"] = TAG + "1.1-R2"
        latest["body"] += "Race'n'Chase Updater 1.1-R2\r\n<!--\r\nUpdater version: 1.1.0.2\r\n-->\r\n"
        items = [history, latest]
        self.assertEqual(self.probe(items, download="self")[-1], "1.1.0.2 902")
        installed = self.stage_install(old, payloads[PREFIX + ".zip"], 901)
        self.assertEqual(self.probe(items, download="apply")[3:],
                         ["parts=0", "base=" + digest(old["engine/manifest.json"])])
        self.assertFalse((installed / "re3.exe").exists())
        for key, data in target.items():
            self.assertEqual((installed / key).read_bytes(), data, key)

    def test_cumulative_updates_all_bases_with_one_asset(self):
        bases, target, releases, payload = self.cumulative()
        personal = {"race-n-chase.ini": b"[Game]\nDataPath=C:\\GTA\n", "Demo.lnk": b"local link",
                    "userfiles/story/GTA3sf1.b": b"save", "modloader/Loose/Car.txd": b"mine"}
        for version, old in bases.items():
            with self.subTest(version=version), tempfile.TemporaryDirectory(dir=self.folder) as temp:
                self.root = Path(temp)
                root = self.stage_install({**old, **personal}, payload)
                self.assertIn("parts=1", self.probe(releases, download="apply"))
                for path, data in {**target, **personal}.items():
                    self.assertEqual((root / path).read_bytes(), data, path)
                self.assertFalse((root / "modloader/City/Old.dff").exists())
                self.assertFalse((root / "Instructions.txt").exists())

    def test_full_and_patch_updates_keep_personal_files_with_listed_bases(self):
        bases, patch_target, releases, patch = self.cumulative()
        latest, payloads, full_target = self.compact(player=b"replacement engine")
        latest["tag_name"] = "open-beta-win64-1.0-R5"
        personal = {"race-n-chase.ini": b"[Game]\nDataPath=C:\\GTA\n", "Demo.lnk": b"local link",
                    "userfiles/story/GTA3sf1.b": b"save", "modloader/Loose/Car.txd": b"mine"}
        for index, version in enumerate(WITHDRAWN):
            old = bases[version]
            history = releases[index]
            for full in (False, True):
                with self.subTest(version=version, full=full), tempfile.TemporaryDirectory(dir=self.folder) as temp:
                    self.root = Path(temp)
                    installed = self.stage_install({**old, **personal}, patch)
                    items, target = [history, releases[-1]], patch_target
                    if full:
                        self.assertEqual(self.probe([history, latest], download="plan")[3:],
                                         ["parts=0", "base=" + digest(old["engine/manifest.json"])])
                        # The older patch does not reach the replacement player.
                        items = [history, releases[-1], latest]
                        target = full_target
                        (self.root / "responses/901").write_bytes(payloads[PREFIX + ".zip"])
                    result = self.probe(items, download="apply")
                    self.assertEqual(result[3:], ["parts=0" if full else "parts=1",
                                                 "base=" + digest(old["engine/manifest.json"])])
                    for path, data in {**target, **personal}.items():
                        self.assertEqual((installed / path).read_bytes(), data, path)
                    self.assertFalse((installed / "modloader/City/Old.dff").exists())

    def test_full_r9_update_ignores_the_older_r8_patch(self):
        bases, history = {}, []
        patch = "Update-Race-n-Chase-1.0-R8.zip"
        for day in (6, 7, 8):
            version = f"1.0-R{day}"
            old = {**fixture(), "Read Me.txt": version.encode()}
            old["engine/manifest.json"] = json.dumps({k: digest(v) for k, v in old.items()}).encode()
            source = digest(old["engine/manifest.json"])
            assets = {PREFIX + ".zip": bytes(16000)}
            lines = ["Manifest SHA-256: " + source]
            if day == 8:
                assets[patch] = b"earlier cumulative patch"
                for label, files in bases.items():
                    lines.append(f"{patch}: {label} {digest(files['engine/manifest.json'])} {source}")
            history.append(dict(release(day, assets), tag_name="open-beta-win64-" + version, body="\n".join(lines)))
            bases[version] = old

        latest, payloads, target = self.compact(player=b"R9 replacement engine")
        latest["tag_name"] = "open-beta-win64-1.0-R9"
        latest["body"] += "Updater version: 1.0.4.6\r\n"
        feed = [*history, latest]
        self.assertEqual(self.probe(feed, download="self")[-1], "1.0.4.6 902")
        personal = {"race-n-chase.ini": b"[Game]\nDataPath=C:\\GTA\n", "modloader/Loose/Car.txd": b"mine"}
        for profile in ("classic", "demo", "story"):
            personal[f"userfiles/{profile}/GTA3sf1.b"] = profile.encode()
        for version, files in bases.items():
            with self.subTest(version=version), tempfile.TemporaryDirectory(dir=self.folder) as temp:
                self.root = Path(temp)
                root = self.stage_install({**files, **personal}, payloads[PREFIX + ".zip"], asset=901)
                if version != "1.0-R8":
                    self.assertIn("parts=1", self.probe(history, download="plan"))
                self.assertEqual(self.probe(feed, download="apply")[3:],
                                 ["parts=0", "base=" + digest(files["engine/manifest.json"])])
                for key, data in {**target, **personal}.items():
                    self.assertEqual((root / key).read_bytes(), data, key)

    def test_pinned_inventories_order_stable_releases_and_opted_in_candidates(self):
        item = self.compact()[0]
        r9 = "7d8b722395be9c35b8f46e61e3a2550ad5dae8b5d87a7514007df993830b4a78"
        rc = self.candidate()[0]
        self.assertEqual(self.probe([rc], previews=True, download="version", extra=(r9,))[-1], "1")
        self.assertEqual(self.probe([rc], download="version", extra=(r9,)), [])
        for version, preview, expected in (("1.0", False, "-1"), ("1.0-R2", False, "0"),
                                           ("1.1-RC1", True, "1"), ("1.0-R10", False, "1")):
            with self.subTest(version=version, preview=preview):
                row = dict(item, tag_name="open-beta-win64-" + version, prerelease=preview)
                self.assertEqual(self.probe([row], previews=True, download="version",
                                            extra=(WITHDRAWN["1.0-R2"],))[-1], expected)

    def test_listed_inventory_requires_strictly_newer_version_even_when_republished(self):
        bases, _, rows, patch = self.cumulative()
        source = rows[2]
        old = bases["1.0-R3"]
        root = self.stage_install(old, patch)
        candidate = self.compact()[0]  # Published later than every base in this feed.
        prefix = "open-beta-win64-"
        def plan(version, sources=(source,), preview=False):
            target = dict(candidate, tag_name=prefix + version, prerelease=preview)
            return self.probe([*sources, target], previews=True, download="order")[3:]

        older = ["parts=0", "base=none", "newer=True"]
        refuse = ["parts=0", "base=none", "newer=False"]
        allow = ["parts=0", "base=" + digest(old["engine/manifest.json"]), "newer=False"]
        for version in ("1.0", "1.0-R2", "1.0.0", "0.9-R50"):
            self.assertEqual(plan(version), older, version)
        for version in ("1.0-R3", "1.0.0.0-R3", "1.0-R03", "1.0-R0", "1.0-R1000000", "unknown"):
            self.assertEqual(plan(version), refuse, version)
        for version in ("1.0-R10", "1.0.1", "2.0"):
            self.assertEqual(plan(version), allow, version)
        self.assertEqual(plan("1.0-R4", preview=True), refuse)
        self.assertEqual(plan("1.0-R4", [dict(source, tag_name="unversioned")]), refuse)
        self.assertEqual(plan("1.0-R4", [dict(source, tag_name="v1.0")]), refuse)
        self.assertEqual(plan("1.0-R4", [source, dict(source, tag_name=prefix + "1.0-R2")]), refuse)
        (root / "re3.exe").write_bytes(b"edited")
        self.assertEqual(plan("1.0-R2"), refuse)
        self.assertEqual(list((self.root / "download").iterdir()), [])

    def test_pinned_inventory_cannot_be_relabelled_in_a_stale_feed(self):
        source = dict(self.cumulative()[2][1], body="Manifest SHA-256: " + WITHDRAWN["1.0-R2"])
        candidate = dict(self.compact()[0], tag_name="open-beta-win64-1.0")
        def order(*rows):
            return self.probe(rows, download="version", extra=(WITHDRAWN["1.0-R2"],))[-1]
        self.assertEqual(order(candidate), "-1")
        self.assertEqual(order(source, candidate), "-1")
        self.assertEqual(order(dict(source, tag_name="open-beta-win64-0.9"), candidate), "unknown")
        self.assertEqual(order(dict(candidate, tag_name="open-beta-win64-1.0-R8",
                                    body="Manifest SHA-256: " + WITHDRAWN["1.0"])), "unknown")

    def test_development_receipt_must_match_local_files_and_reviewed_successor(self):
        bases, _, rows, payload = self.cumulative()
        old = bases["1.0-R3"]
        folder = self.stage_install(old, payload)
        path = folder / "userfiles/development.json"
        path.parent.mkdir(exist_ok=True)
        commit, inventory = "a" * 40, digest(old["engine/manifest.json"])
        receipt = dict(Format=1, Base="open-beta-win64-1.0-R3", Commit=commit, Inventory=inventory)
        target = dict(self.compact()[0], tag_name="open-beta-win64-1.0-R10")
        approved = dict(target, body=target["body"] + f"\nSupersedes development: {commit} {inventory}")

        def result(*feed):
            return self.probe(feed, download="receipt")[3:]

        for contents in ("{", "x" * 1025, "null", json.dumps(dict(receipt, Format=0)),
                         json.dumps(dict(receipt, Base="older")), json.dumps(dict(receipt, Commit="abc")),
                         json.dumps(dict(receipt, Inventory="0" * 64))):
            with self.subTest(contents=contents[:16]):
                path.write_text(contents, encoding="utf-8")
                self.assertEqual(result(approved), ["unknown", "none"])
        path.write_text(json.dumps(dict(receipt, Base=TAG + "1.1-RC1")), encoding="utf-8")
        self.assertEqual(result(approved), ["1.1-RC1 + aaaaaaa False", "none"])
        final = dict(approved, tag_name=TAG + "1.1")
        self.assertEqual(result(final), ["1.1-RC1 + aaaaaaa True", inventory])
        path.write_text(json.dumps(receipt), encoding="utf-8")
        self.assertEqual(result(target), ["1.0-R3 + aaaaaaa False", "none"])
        self.assertEqual(result(approved), ["1.0-R3 + aaaaaaa True", inventory])
        self.assertEqual(result(*rows), ["unknown", "none"])
        (folder / "re3.exe").write_bytes(b"changed")
        self.assertEqual(result(approved), ["unknown", "none"])

    def test_development_transition_requires_unique_exact_selected_release_approval(self):
        bases, _, rows, patch = self.cumulative()
        installed = bases["1.0-R3"]
        self.stage_install(installed, patch)
        base = "open-beta-win64-1.0-R3"
        commit, inventory = "a" * 40, digest(installed["engine/manifest.json"])
        candidate = dict(self.compact()[0], tag_name="open-beta-win64-1.0-R10")
        target = candidate["body"].split()[-1]
        line = f"Supersedes development: {commit} {inventory}"
        other = f"Supersedes development: {'b' * 40} {'c' * 64}"

        def declared(*lines):
            return dict(candidate, body=candidate["body"] + "\r\n".join(lines))

        def check(item, tag=base, revision=commit, source=inventory, previous=()):
            return self.probe([*previous, item], previews=True, download="development",
                              extra=(tag, revision, source))[3:]

        approved = declared(line, other)
        self.assertEqual(check(approved), ["True", "True", "False", "False"])
        self.assertEqual(check(approved, revision="b" * 40, source="c" * 64)[1], "True")
        self.assertEqual(self.probe([approved], download="plan")[3:], ["parts=0", "base=none"])
        for tag in ("", "1.0-R3", "open-beta-win64-1.0-R03", candidate["tag_name"],
                    "open-beta-win64-1.0-R11"):
            self.assertEqual(check(approved, tag=tag)[:2], ["False", "False"], tag)
        for item in (candidate, declared(line, line), declared(line, line.replace(commit, "b" * 40)),
                     declared(line.upper()), declared(line + " junk"), declared(other),
                     dict(approved, prerelease=True, tag_name=TAG + "1.1-RC1"), dict(approved, tag_name="open-beta-win64-bad"),
                     dict(approved, body=approved["body"].replace(target, inventory))):
            self.assertEqual(check(item)[1], "False", item["body"])
        self.assertEqual(check(approved, revision="d" * 40)[1], "False")
        self.assertEqual(check(approved, source=inventory.upper())[1], "False")
        previous = dict(rows[0], body=rows[0]["body"] + "\n" + line)
        self.assertEqual(check(candidate, previous=[previous])[1], "False")
        self.assertEqual(check(candidate, source=target.upper())[2:], ["True", "False"])
        self.assertEqual(check(candidate, previous=[rows[2]])[2:], ["True", "False"])
        self.assertEqual(check(candidate, source=WITHDRAWN["1.0"].upper())[2:], ["True", "True"])

    def test_unknown_or_modified_bases_never_authorize_in_place_recovery(self):
        bases, _, releases, patch = self.cumulative()
        latest = self.compact()[0]
        latest["tag_name"] = "open-beta-win64-1.0-R5"
        old = bases["1.0"]
        # A patch can name an otherwise valid unrecognized inventory. Its
        # declaration must not give the updater permission to delete files.
        for case, files in (("unrecognized", bases["1.0-R3"]),
                            ("edited manifest", {**old, "engine/manifest.json": old["engine/manifest.json"] + b"\n"}),
                            ("edited player", {**old, "re3.exe": b"locally modified"})):
            with self.subTest(case=case), tempfile.TemporaryDirectory(dir=self.folder) as temp:
                self.root = Path(temp)
                self.stage_install(files, patch)
                for items in ([releases[0], releases[-1]], [releases[0], latest]):
                    self.assertEqual(self.probe(items, download="plan")[3:], ["parts=0", "base=none"])

    def test_cumulative_rejects_bad_entries_and_does_not_modify_source(self):
        for change in (lambda d: d.update({"Files/../outside": b"bad"}),
                       lambda d: d.update({"Files/re3.exe": fixture()["re3.exe"]}),
                       lambda d: d.update({"Files/RACE-N-CHASE.INI": b"bad"}),
                       lambda d: d.update({"Files/Other.txt": b"undeclared"}),
                       lambda d: d.update({"Files/read me.txt": b"duplicate"}),
                       lambda d: d.pop("Defaults/Demo.lnk"),
                       lambda d: d.update({"Files/engine/manifest.json": b"wrong"})):
            with self.subTest(change=change), tempfile.TemporaryDirectory(dir=self.folder) as temp:
                self.root = Path(temp)
                bases, _, releases, payload = self.cumulative(change)
                root = self.stage_install(bases["1.0-R3"], payload)
                self.probe(releases, failure=True, download="apply")
                self.assertEqual((root / "Read Me.txt").read_bytes(), b"1.0-R3")

    def test_cumulative_rejects_ambiguous_or_unverified_routes(self):
        bases, _, releases, payload = self.cumulative()
        root = self.stage_install(bases["1.0-R3"], payload)
        row = releases[-1]
        self.assertIn("parts=0", self.probe([row], download="patch"))
        row["body"] += "\n" + row["body"].splitlines()[-1]
        self.assertIn("parts=0", self.probe(releases, download="patch"))
        row["body"] = row["body"].rsplit("\n", 1)[0]
        (root / "Read Me.txt").write_bytes(b"edited")
        self.assertIn("parts=0", self.probe(releases, download="patch"))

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
