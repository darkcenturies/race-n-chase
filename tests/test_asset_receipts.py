"""Exercise the real standalone data cache without opening a game."""
import gzip
import hashlib
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from xml.etree import ElementTree as ET

from mods.open_beta.recipes import Recipes
from tools.open_beta.build import build_profile_library


PROBE = r"""
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using System.Xml.Linq;
using GtaCollection;

class Probe {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern bool CreateHardLink(string link, string source, IntPtr reserved);
    [DllImport("kernel32.dll")]
    static extern bool GetProcessIoCounters(IntPtr process, [Out] ulong[] counters);
    static long ReadCounter(int index) {
        var counts = new ulong[6];
        using (var process = Process.GetCurrentProcess())
            if (!GetProcessIoCounters(process.Handle, counts)) throw new IOException("I/O counters");
        return (long)counts[index];
    }
    static long ReadOperations() { return ReadCounter(0); }
    static long BytesRead() { return ReadCounter(3); }

    static void Check(bool value, string message) {
        if (!value) throw new Exception(message);
    }
    static string cache = Path.GetFullPath("cache"), original = Path.GetFullPath("original");
    static XElement recipes;
    static void Import() { BetaAssets.ValidateImport(original, recipes, cache); }
    static void Build() { BetaAssets.Build(cache, original, cache, cache, recipes); }
    static long Stage() {
        long start = BytesRead();
        Import();
        Build();
        return BytesRead() - start;
    }

    static void RejectEdit(string path, string receipt, Action action) {
        string before = File.ReadAllText(receipt);
        var timestamp = File.GetLastWriteTimeUtc(path);
        using (var stream = File.OpenWrite(path)) stream.WriteByte(1);
        File.SetLastWriteTimeUtc(path, timestamp);
        try { action(); throw new Exception("accepted changed " + path); }
        catch (InvalidDataException) {}
        Check(File.ReadAllText(receipt) == before, "failed check advanced receipt");
        using (var stream = File.OpenWrite(path)) stream.WriteByte(0);
        action();
    }

    static XElement ReadRecipes() {
        var owner = Thread.CurrentThread;
        using (var started = new ManualResetEventSlim())
        using (var ready = new ManualResetEventSlim())
        using (var read = new FirstLaunch.PendingRecipes(() => {
            started.Set();
            Check(Thread.CurrentThread != owner && ready.Wait(5000), "recipe reader did not overlap setup");
            return BetaAssets.LoadRecipes();
        })) {
            Check(started.Wait(5000), "reader did not start before Finish");
            ready.Set();
            return read.Finish();
        }
    }

    static void CheckCompatibleInputs() {
        var saved = recipes;
        recipes = XElement.Load("variants.xml");
        string source = Path.Combine(original, "data/particle.cfg");
        string output = Path.Combine(cache, "generated/particle.bin");
        string receipt = Path.Combine(cache, "verified-original.txt");
        var entry = recipes.Elements("source").Single(f => (string)f.Attribute("path") == "data/particle.cfg");
        string canonical = (string)entry.Attribute("sha");
        File.WriteAllText(source, "ABzzEF-translation");
        Stage();
        Check(File.ReadAllText(output) == "EFABAB", "wrong output from alternate original");
        Check(!BetaAssets.ValidatedSource(original, "data/particle.cfg", canonical), "variant became a full-file match");
        string before = File.ReadAllText(receipt);
        File.Delete(output);
        Stage();
        Check(File.ReadAllText(output) == "EFABAB" && File.ReadAllText(receipt) == before, "warm variant rebuild");
        using (BetaAssets.TrackMounts(cache, original, recipes)) {
            Check(CreateHardLink(source+".link", source, IntPtr.Zero), "variant hardlink");
            try { using (File.OpenWrite(source+".link")) throw new Exception("variant lost lock"); }
            catch (IOException) {}
            File.Delete(source+".link");
        }
        before = File.ReadAllText(receipt);
        File.Delete(output);
        File.WriteAllText(source, "ABzzXF");
        try { Build(); throw new Exception("trusted source changed after validation"); }
        catch (InvalidDataException) {}
        Check(!File.Exists(output), "installed partial output");
        foreach (var bad in new[] {"ABzzXF", "ABzzE", "XBzzEF"}) {
            File.WriteAllText(source, bad);
            try { Import(); throw new Exception("accepted missing or changed copy"); }
            catch (InvalidDataException) {}
            Check(File.ReadAllText(receipt) == before, "failed variant advanced receipt");
        }
        File.WriteAllText(source, "ABzzEF");
        recipes.Attribute("validation").Remove();
        try { Import(); throw new Exception("legacy recipe accepted another file"); }
        catch (InvalidDataException) {}
        recipes.SetAttributeValue("validation", "outputs");
        // Reorder sectors, rename the index rows by case, and change bytes of
        // main.scm that the generated script replaces. No original EXE.
        string image = Path.Combine(original, "models/gta3.img");
        string index = Path.Combine(original, "models/gta3.dir");
        byte[] stockIndex = File.ReadAllBytes(index);
        string script = Path.Combine(original, "data/main.scm");
        string model = Path.Combine(cache, "generated/model.bin");
        string mission = Path.Combine(cache, "generated/mission.bin");
        File.WriteAllBytes(image, File.ReadAllBytes("alternate.img"));
        File.WriteAllBytes(index, File.ReadAllBytes("alternate.dir"));
        using (var stream = File.OpenWrite(script)) { stream.Position = 32; stream.WriteByte(9); }
        File.Delete(model);
        File.Delete(mission);
        Stage();
        Check(Collection.VerifiedImport(original), "downstream validator rejected compatible outputs");
        Check(!Collection.VerifiedImport(cache), "trusted another path");
        Check(File.ReadAllText(model) == "ABC" && File.ReadAllBytes(mission).SequenceEqual(new byte[4]),
            "named archive lookup or script restore failed");
        Stage();
        // An existing cached output must not hide a newly incompatible source.
        File.WriteAllBytes(index, stockIndex);
        try { Import(); throw new Exception("accepted mixed stock index and reordered archive"); }
        catch (InvalidDataException) {}
        File.WriteAllBytes(index, File.ReadAllBytes("alternate.dir"));
        Stage();
        using (var stream = File.OpenWrite(image)) { stream.Position = 2050; stream.WriteByte(0); }
        try { Import(); throw new Exception("accepted changed model"); }
        catch (InvalidDataException) {}
        File.WriteAllBytes(image, File.ReadAllBytes("alternate.img"));
        using (var stream = File.OpenWrite(script)) stream.WriteByte(7);
        try { Import(); throw new Exception("accepted changed mission"); }
        catch (InvalidDataException) {}
        using (var stream = File.OpenWrite(script)) stream.WriteByte(0);
        File.WriteAllText(index, "broken");
        try { Import(); throw new Exception("accepted invalid directory"); }
        catch (InvalidDataException) {}
        File.WriteAllBytes(index, File.ReadAllBytes("alternate.dir"));
        File.Delete(model);
        Stage();
        Check(File.ReadAllText(model) == "ABC", "failed recovery");
        File.Delete(output);
        // Verify all outputs before publishing any newly prepared files.
        var late = new XElement("file", new XAttribute("path","generated/late.bin"),
            new XAttribute("size", "1"), new XAttribute("sha", canonical),
            new XElement("copy", new XAttribute("source", "data/main.scm"), new XAttribute("size", "1")));
        recipes.Add(late);
        try { Build(); throw new Exception("accepted late output error"); }
        catch (InvalidDataException) {}
        Check(!File.Exists(output) && !Directory.GetFiles(Path.GetDirectoryName(output),"*.tmp").Any(),
            "published a partial set");
        late.Remove();
        // A valid source check does not authorize an incorrect generated file.
        recipes.Element("file").SetAttributeValue("sha", canonical);
        try { Stage(); throw new Exception("accepted incorrect final digest"); }
        catch (InvalidDataException) {}
        Check(!File.Exists(output), "published unverified output");
        recipes = saved;
    }

    static void CheckRecipeFailure() {
        var failure = new InvalidDataException("recipe error");
        try {
            using (var read = new FirstLaunch.PendingRecipes(() => { throw failure; }))
                read.Finish();
            throw new Exception("accepted recipe error");
        } catch (InvalidDataException ex) { Check(ex == failure, "changed recipe error"); }
        bool locked = false;
        try {
            using (SetupGuard.OpenSession(cache))
            using (var read = new FirstLaunch.PendingRecipes(() => {
                try { using (SetupGuard.OpenSession(cache)) {} }
                catch (InvalidOperationException) { locked = true; }
                throw failure;
            })) throw new IOException("layout error");
        } catch (IOException ex) {
            Check(ex.Message == "layout error" && locked, "lost layout error or released session before reader");
        }
    }

    static void CheckLocationRules() {
        var start = new ProcessStartInfo { UseShellExecute = false };
        const string key = "GTA_COLLECTION_LOCATIONS";
        const string team = "GTA_COLLECTION_CREDITS_TEAM";
        const string groups = "GTA_COLLECTION_MOD_GROUPS";
        const string session = "session\tstory\trole\tstory\nsession\tlinked\trole\tstory\nsession\tlinked\trole\tdemo\n" +
            "session-file\tmenu\tfixture-menu.tsv\nsession-file\tlocations\tMap/positions.dat\nsession-file\tcredits\tTeam/roll.txt\n";
        Directory.CreateDirectory("engine/profiles");
        File.WriteAllText("engine/profiles/resources.tsv", session);
        var story = new Edition("Custom Story", "re3", "beta", "GTA III Beta", "story");
        start.EnvironmentVariables[key] = "inherited";
        start.EnvironmentVariables[team] = "inherited";
        Collection.SetStoryEnvironment(start, story, false, false);
        Check(start.EnvironmentVariables[key] == "", "missing rules in older install");
        Check(start.EnvironmentVariables[team] == "", "missing team in older install");
        Check(start.EnvironmentVariables[groups] == "", "missing catalog in older install");
        string menu = Path.GetFullPath("engine/profiles/fixture-menu.tsv");
        File.WriteAllText(menu, "# fixture");
        const string prefix = "GTA_COLLECTION_TABLE_";
        string[] tables = { "world", "vehicles", "missions", "interface", "room", "radio", "rewards", "glass", "features", "resources", "groups", "weapons", "scripts", "outfits", "loading" };
        foreach (var name in tables) File.WriteAllText("engine/profiles/" + name + ".tsv", "# fixture");
        File.WriteAllText("engine/profiles/resources.tsv", session + String.Join("\n", tables.Select(name =>
            "table\t" + name + "\t" + (name == "room" ? "@clean" :
            name == "vehicles" || name == "missions" || name == "interface" ? "GTA III Beta" : "*"))));
        foreach (var mode in new[] { story, new Edition("GTA III Beta","re3","beta",null,"demo"), new Edition("Clean re3","re3",null) }) {
            Collection.SetStoryEnvironment(start, mode, false, false);
            foreach (var name in tables) {
                bool enabled = name == "room" ? mode.IsClean : !mode.IsClean || name == "world" || name == "radio" || name == "rewards" || name == "glass" || name == "features" || name == "resources" || name == "groups" || name == "weapons" || name == "scripts" || name == "outfits" || name == "loading";
                Check(start.EnvironmentVariables[prefix + name] ==
                      (enabled ? Path.GetFullPath("engine/profiles/" + name + ".tsv") : ""), "profile table " + name);
            }
            Collection.SetStoryEnvironment(start, mode, true, false);
            foreach (var name in tables) Check(start.EnvironmentVariables[prefix + name] == "", "stock " + name);
        }
        string roll = Path.GetFullPath("modloader/Team/roll.txt");
        Directory.CreateDirectory(Path.GetDirectoryName(roll));
        File.WriteAllText(roll, "TITLE\nNAME\n");
        string file = Path.GetFullPath("modloader/Map/positions.dat");
        Directory.CreateDirectory(Path.GetDirectoryName(file));
        File.WriteAllText(file, "# fixture");
        Collection.SetStoryEnvironment(start, story, false, false);
        Check(start.EnvironmentVariables[key] == file, "Story rules path");
        Check(start.EnvironmentVariables[team] == roll, "Story team path");
        Check(start.EnvironmentVariables[groups] == menu, "Story pack catalog");
        foreach (var name in new[] { "GTA III Beta", "Clean re3", "GTA III Forever", "GTA 2000" }) {
            start.EnvironmentVariables[key] = file;
            Collection.SetStoryEnvironment(start, new Edition(name, "re3", null, null, name == "GTA III Beta" ? "demo" : ""), false, false);
            Check(start.EnvironmentVariables[key] == "", "inherited Story rules in " + name);
            Check(start.EnvironmentVariables[team] == "", "inherited Story credits in " + name);
            Check(start.EnvironmentVariables[groups] == (name == "GTA III Beta" ? menu : ""), "profile menu in " + name);
        }
        foreach (bool stock in new[] { true, false }) {
            start.EnvironmentVariables[key] = file;
            Collection.SetStoryEnvironment(start, story, stock, !stock);
            Check(start.EnvironmentVariables[key] == "", "stock or configure inherited Story rules");
            Check(start.EnvironmentVariables[groups] == "", "stock or configure inherited catalog");
        }
    }

    static int Main(string[] args) {
        try {
            CheckLocationRules();
            CheckRecipeFailure();
            recipes = ReadRecipes();
            const int size = 4194304;
            string source = Path.Combine(original, "data/main.scm");
            string output = Path.Combine(cache, "generated/data.bin");
            string imports = Path.Combine(cache, "verified-original.txt");
            string assets = Path.Combine(cache, "verified-assets.txt");
            Check(Stage() >= size, "cold validation");
            Check(File.ReadAllLines(imports).Length == 3 && File.ReadAllLines(assets).Length == 3,
                  "receipt must include new files and small files");
            var first = File.ReadAllText(assets);
            Check(Stage() < size / 2 && File.ReadAllText(assets) == first, "warm reread");
            var audio = new XElement(recipes);
            var track = XElement.Parse("<file path='radio.wav' size='2' sha='bad'>" +
                "<flac path='broken.flac' size='2' sha='bad'/></file>");
            audio.Add(track);
            Func<int> workers = () => BetaAssets.IndependentTracks(cache, audio.Elements("file").ToList()).Count;
            Check(workers() == 1, "independent track should overlap");
            var dependent = XElement.Parse("<file path='later'><reuse path='RADIO.wav'/></file>");
            audio.Add(dependent);
            Check(workers() == 0, "reuse must wait for its source");
            dependent.Remove();
            File.WriteAllText(Path.Combine(cache, "broken.flac"), "broken");
            try { BetaAssets.Build(cache, original, cache, cache, audio); throw new Exception("accepted bad track"); }
            catch (InvalidDataException ex) { Check(ex.Message.Contains("broken.flac"), "wrong worker failure"); }
            Check(!File.Exists(Path.Combine(cache, "radio.wav")) && !Directory.GetFiles(cache, "*.tmp").Any(),
                  "worker left incomplete output");
            Check(File.ReadAllText(assets) == first && Stage() < size/2, "worker failure advanced receipt or held lock");
            File.WriteAllText(Path.Combine(cache, "radio.wav"), "existing");
            Check(workers() == 0, "warm track scheduled for decode");
            string sha = (string)recipes.Element("source").Attribute("sha");
            Check(BetaAssets.ValidatedSource(original, "data/main.scm", sha), "missing validation");
            Check(!Collection.VerifiedImport(original), "engine pin ignored");
            using (BetaAssets.TrackMounts(cache, original, recipes)) {
                foreach (string file in new[] {source, output}) {
                    Check(CreateHardLink(file+".link", file, IntPtr.Zero), "link creation");
                    using (var read = File.OpenRead(file+".link")) Check(read.Length == size, "mount read");
                    try { using (File.OpenWrite(file+".link")) throw new Exception("write lock missing"); }
                    catch (IOException) {}
                }
            }
            Check(Stage() < size/2, "link creation invalidated receipts");
            using (BetaAssets.TrackMounts(cache, original, recipes)) {
                File.Delete(source+".link");
                File.Delete(output+".link");
            }
            Check(Stage() < size/2, "link removal invalidated receipts");
            string before = File.ReadAllText(imports);
            using (BetaAssets.TrackMounts(cache, original, recipes)) {
                File.Move(source, source+".old");
                File.Copy(source+".old", source);
            }
            Check(File.ReadAllText(imports) == before && Stage() >= size, "trusted swapped file");
            before = File.ReadAllText(assets);
            var oldWrite = File.GetLastWriteTimeUtc(output);
            using (var stream = File.OpenWrite(output)) stream.WriteByte(1);
            File.SetLastWriteTimeUtc(output, oldWrite);
            using (BetaAssets.TrackMounts(cache, original, recipes)) {
                Check(CreateHardLink(output+".link", output, IntPtr.Zero), "changed link creation");
                File.Delete(output+".link");
            }
            Check(File.ReadAllText(assets) == before, "trusted preexisting change");
            try { Build(); throw new Exception("accepted preexisting change"); }
            catch (InvalidDataException) {}
            using (var stream = File.OpenWrite(output)) stream.WriteByte(0);
            Build();
            RejectEdit(source, imports, Import);
            RejectEdit(output, assets, Build);
            RejectEdit("cache/generated/small.bin", assets, Build);
            Check(Stage() < size / 2, "repeat hash after repair");
            // Replace the file with identical content, length and timestamps.
            File.Copy(source, source+".new");
            File.SetCreationTimeUtc(source+".new", File.GetCreationTimeUtc(source));
            File.SetLastWriteTimeUtc(source+".new", File.GetLastWriteTimeUtc(source));
            File.Replace(source+".new", source, null);
            Check(!BetaAssets.ValidatedSource(original, "data/main.scm", sha), "replacement trusted");
            long delta = Stage();
            Check(delta >= size && delta < size + size/2, "expected only one rehash");
            // Invalidate both receipts after JIT and fixture creation. Check actual
            // file reads, independent of disk speed or the Windows page cache.
            recipes.SetAttributeValue("revision", "2");
            long start = ReadOperations();
            Check(Stage() >= 2*size, "recipe change did not invalidate both receipts");
            long coldReads = ReadOperations() - start;
            start = ReadOperations();
            Check(Stage() < size/2, "warm cache after recipe change");
            long warmReads = ReadOperations() - start;
            Console.WriteLine("Read operations: cold={0} warm={1}", coldReads, warmReads);
            Check(coldReads > warmReads && coldReads <= 2*size / 16384,
                  "expected large reads on cold validation and fewer reads on warm validation");
            File.Delete(output);
            start = ReadOperations();
            Stage();
            Check(ReadOperations() - start <= size / 16384, "small reads while verifying generated data");
            Check(File.Exists(output) && Stage() < size/2, "missing output recovery");
            // Simulate an import with one original span, one shared block, and
            // an editable directory that must never accept code or traversal.
            string package = Directory.CreateDirectory("package").FullName;
            Directory.CreateDirectory("package/engine");
            string asset = "package/modloader/Test/sample.txd";
            string mounted = "cache/modloader/shared/Test/sample.txd";
            var setup = XElement.Load("install");
            Action install = () => BetaAssets.Build(cache, original, cache, package, setup);
            File.WriteAllText("package/engine/import.bin", "corrupt");
            try { install(); throw new Exception("accepted corrupt import library"); }
            catch (InvalidDataException) {}
            Check(!File.Exists(asset), "partial file on failed import");
            File.WriteAllText("package/engine/import.bin", "test");
            install();
            Check(File.ReadAllText(asset) == "\0\0test" && File.ReadAllText(mounted) == "\0\0test",
                "loose file or mount missing");
            File.Delete(asset);
            install();
            Check(File.ReadAllText(asset) == "\0\0test", "repair missing loose file");
            foreach (var invalid in new[]{ "modloader/../bad.txd", "modloader/Test/file.asi", "engine/bad.txd" }) {
                setup.Element("file").SetAttributeValue("install", invalid);
                try { install(); throw new Exception("accepted invalid install path"); }
                catch (InvalidDataException) {}
            }
            CheckCompatibleInputs();
            recipes.Element("source").SetAttributeValue("path", "../escape");
            try { Import(); throw new Exception("accepted traversal"); }
            catch (InvalidDataException) {}
            Check(!BetaAssets.ValidatedSource(original, "data/main.scm", sha), "stale successful import");
            return 0;
        } catch (Exception ex) { Console.Error.WriteLine(ex); return 1; }
    }
}
"""


class AssetReceipts(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows file identity and change time")
    def test_change_only_validation(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "original/data").mkdir(parents=True)
            (root / "cache").mkdir()
            recipe = "<assets>"
            for name, output, size in (("main.scm", "data.bin", 4194304), ("small.dat", "small.bin", 24)):
                data = bytes(size)
                sha = hashlib.sha256(data).hexdigest()
                (root / "original/data" / name).write_bytes(data)
                recipe += (f'<source path="data/{name}" sha="{sha}"/>'
                           f'<file path="generated/{output}" size="{size}" sha="{sha}">'
                           f'<copy source="data/{name}" size="{size}"/></file>')
            (root / "engine").mkdir()
            (root / "original/models").mkdir()
            import struct
            (root / "original/anim").mkdir()
            (root / "original/anim/ped.ifp").write_bytes(b"fixture")
            (root / "original/data/gta3.dat").write_bytes(b"fixture")
            a, b = b"xABC".ljust(2048,b"\0"), b"yDEF".ljust(2048,b"\0")
            (root / "original/models/gta3.img").write_bytes(a+b)
            (root / "original/models/gta3.dir").write_bytes(
                struct.pack("<II24sII24s",0,1,b"a.dff",1,1,b"b.dff"))
            (root / "alternate.img").write_bytes(b+a)
            (root / "alternate.dir").write_bytes(
                struct.pack("<II24sII24s",0,1,b"b.dff",1,1,b"A.DFF"))
            variant = Recipes.__new__(Recipes)
            variant.base = root / "original"
            variant.sources = {"data/particle.cfg": b"ABCDEF", "data/PARTICLE.CFG": b"ABCDEF"}
            variant.xml = ET.Element("assets")
            file = ET.SubElement(variant.xml, "file", path="generated/particle.bin",
                                 size="6", sha=hashlib.sha256(b"EFABAB").hexdigest())
            for offset, key in [(4, "particle.cfg"), (0, "PARTICLE.CFG"), (0, "particle.cfg")]:
                ET.SubElement(file, "copy", source="data/" + key, start=str(offset), size="2")
            for key, name, data, start in (("models/gta3.img","model",b"ABC","1"),
                                           ("data/main.scm","mission",bytes(4),"0")):
                row = ET.SubElement(variant.xml, "file", path=f"generated/{name}.bin",
                                    size=str(len(data)), sha=hashlib.sha256(data).hexdigest())
                ET.SubElement(row, "copy", source=key, start=start, size=str(len(data)))
            variant.write_sources()
            self.assertEqual(len(variant.xml.findall("source")), 4)
            self.assertEqual(variant.xml.get("validation"), "outputs")
            ET.ElementTree(variant.xml).write(root / "variants.xml")
            (root / "engine/recipes.gz").write_bytes(gzip.compress((recipe + "</assets>").encode("ascii")))
            payload = hashlib.sha256(b"test").hexdigest()
            expected = hashlib.sha256(b"\0\0test").hexdigest()
            base = hashlib.sha256(bytes(24)).hexdigest()
            (root / "install").write_text(
                f'<assets><source path="data/small.dat" sha="{base}"/>'
                f'<library path="engine/import.bin" sha="{payload}"/>'
                f'<file path="modloader/shared/Test/sample.txd" install="modloader/Test/sample.txd" '
                f'size="6" sha="{expected}"><copy source="data/small.dat" size="2"/>'
                '<literal start="0" size="4"/></file></assets>', encoding="ascii")
            build_profile_library(root, integrated=True, standalone=True)
            compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
            (root / "Probe.cs").write_text(PROBE, encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", "/platform:x64",
                            "/addmodule:Collection.netmodule", "Probe.cs"], cwd=root, check=True)
            result = subprocess.run([root / "Probe.exe", "--test", "fixture", "verify"], cwd=root,
                                    capture_output=True, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
