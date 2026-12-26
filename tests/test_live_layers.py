"""Exercise the managed game-thread resolver without starting a player."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tools.collection.build import build_profile_library


PROBE = r"""
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using GtaCollection;

class Probe {
    static void Check(bool success, string message) {
        if (!success) throw new Exception(message);
    }

    static string Write(string folder, string name, string text) {
        string path = Path.Combine(folder, name);
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        File.WriteAllText(path, text);
        return path;
    }

    static Mod Part(string root, string id, int priority) {
        var assets = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        assets.Add("timecyc.dat", Write(root, id + @"\timecyc.dat", id));
        return new Mod { Id=id, Name=id, Scope="shared", GameVariant="", Dependencies=new string[0],
                         AssetRoot=Path.Combine(root, id), Priority=priority, DropInAssets=assets };
    }

    static void Synthetic(string root, Edition edition) {
        var baseFiles = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        const string key = @"data\timecyc.dat";
        baseFiles[key] = Write(root, key, "original");
        var layer = new BetaMount(Path.Combine(root,"reset"));
        string model = Write(root,"original.dff","untouched");
        layer.Stream("test.dff",model,null);
        layer.ResetStreams();
        Check(layer.Streams.Count==0 && File.ReadAllText(model)=="untouched","whole image replacement");
        var launch = new List<Mod> { Part(root, "first", 40), Part(root, "second", 0) };
        var selected = new LaunchProfile(new HashSet<string>(new [] { "first" }));
        foreach (int value in new [] { 60, 10, 40, 0, 60 }) {
            Write(root, "collection-mod-changes.txt", "first\nsecond\n# priority\tsecond\t"+value+"\n# complete\n");
            var mods = launch.Select(m => m.Preview()).ToList();
            var next = CollectionModProfile.MenuSelection(root, edition, mods, selected, true);
            var members = CollectionModProfile.LiveMembers(edition, mods, selected, "second");
            var enabled = Collection.Resolve(edition, mods, next.Mods);
            string stage = Collection.StageLiveLayers(root, edition, baseFiles, mods, enabled, members, null);
            Check(File.ReadAllText(Path.Combine(stage, key)) == (value >= 40 ? "second" : "first"), "wrong live priority");
            Check(File.ReadAllText(Path.Combine(stage, "collection-readers.txt")).Trim()=="weather", "reader lost on removal");
            Check(File.ReadAllText(baseFiles[key])=="original" && launch[1].Priority==0 &&
                  selected.Mods.SetEquals(new[]{"first"}), "modified original or launch state");
        }
        launch[0].DropInAssets["timecyc.dat"] = Path.Combine(root, "missing");
        bool rejected = false;
        try { Collection.StageLiveLayers(root, edition, baseFiles, launch, launch, new[]{"first"}, null); }
        catch(IOException) { rejected=true; }
        Check(rejected && File.ReadAllText(Path.Combine(root, @"collection-live\layers", key))=="second",
              "failed composition replaced the active layer");
    }

    static void Real(string root, string content, string game, Edition clean) {
        File.Copy(Path.Combine(content, @"runtime\bundled-mods.xml"), Path.Combine(root, @"runtime\bundled-mods.xml"));
        string ini = Path.Combine(root, @"profiles\Beta.ini");
        string source = Path.Combine(content, @"profiles\Beta.ini");
        if(!File.Exists(source))source=Path.Combine(content,@"..\modloader\.data\Beta-defaults.ini");
        File.Copy(source, ini);
        var files = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (string folder in new[]{"data","text","anim","models","audio","txd"})
            foreach (string file in Directory.GetFiles(Path.Combine(game,folder),"*",SearchOption.AllDirectories))
                files[file.Substring(game.Length+1)] = file;
        foreach(var edition in new[]{clean,Collection.Editions.Single(e=>e.IsBetaStory)}) {
            var mods = Collection.Discover(edition, content);
            var snapshot = Collection.ReadProfile(edition, mods, false);
            CollectionModProfile.Stage(root, edition, mods, snapshot);
            var rows = File.ReadAllLines(Path.Combine(root, "collection-mod-catalog.txt")).Where(s=>s.StartsWith("mod\t"))
                .Select(s=>s.Split('\t')).ToArray();
            var original = rows.Where(r=>r[2]=="1").Select(r=>r[1]).ToList();
            var ids = edition.IsClean ? new[]{"e3-handling",Collection.BetaMenuColours,"beta-gold-bullion","beta-sideways-hand","beta-luigi-maria","e3-orange-radar"} :
                new[]{"e3-handling","pack-beta-vehicles","pack-beta-cast","pack-beta-city","pack-beta-story-cars","pack-beta-radar","pack-beta-peds"};
            if (Environment.GetEnvironmentVariable("RNC_LIVE_FULL")=="1") ids=rows.Select(r=>r[1]).ToArray();
            foreach(string id in ids) {
                var members = CollectionModProfile.LiveMembers(edition, mods, snapshot, id);
                var changed = new List<string>(original);
                if (!changed.Remove(id)) changed.Add(id);
                foreach(var rowsToWrite in new[]{changed,original}) {
                    File.WriteAllLines(Path.Combine(root,"collection-mod-changes.txt"),rowsToWrite.Concat(new[]{"# complete"}));
                    var preview = mods.Select(m=>m.Preview()).ToList();
                    var candidate = CollectionModProfile.MenuSelection(root,edition,preview,snapshot,true);
                    var enabled = Collection.Resolve(edition,preview,candidate.Mods);
                    var watch=System.Diagnostics.Stopwatch.StartNew();
                    if (DirectBeta.SimpleReader(id)) {
                        string dir=DirectBeta.ResolveFiles(root,id,files,enabled,true,null);
                        if(id=="e3-handling") {
                            string cfg=Path.Combine(dir,@"data\handling.cfg");
                            var lines=File.ReadAllLines(Path.Combine(dir,"collection-readers.txt"));
                            Check(lines.SequenceEqual(new[]{"direct","handling"}),"handling route");
                            Check(File.ReadAllBytes(cfg).SequenceEqual(File.ReadAllBytes(files[@"data\handling.cfg"]))!=
                                rowsToWrite.Contains(id),"handling winner");
                        }
                    }
                    else {
                        string stage = Collection.StageLiveLayers(root,edition,files,preview,enabled,members,null);
                        Check(File.Exists(Path.Combine(stage,@"data\gta3.dat")),id);
                        var index=File.ReadAllLines(Path.Combine(stage,"collection-stream-sources.txt"));
                        Check(index.All(line=>File.Exists(line.Split('\t')[1])),"invalid stream source");
                        if(id=="e3-orange-radar")
                            Check(index.Any(line=>line.StartsWith("radar00.txd\t"))==rowsToWrite.Contains(id),"stale radar");
                    }
                    Console.WriteLine("{0} {1} {2} {3}ms",edition.Name,id,rowsToWrite.Contains(id),watch.ElapsedMilliseconds);
                }
            }
        }
    }

    static int Main(string[] args) {
        try {
            string root = Collection.Root;
            Directory.CreateDirectory(Path.Combine(root,"profiles"));
            var clean = Collection.CleanEditions.Single(e=>e.Engine=="re3");
            Synthetic(root,clean);
            if(args.Length==2) Real(root,args[0],args[1],clean);
            return 0;
        } catch(Exception e) { Console.Error.WriteLine(e); return 1; }
    }
}
"""


@unittest.skipUnless(os.name == "nt", "Windows .NET Framework")
class LiveLayersTest(unittest.TestCase):
    def test_recompose_without_relaunch(self):
        with TemporaryDirectory() as temp:
            binary = Path(temp).resolve() / "runtime/re3"
            binary.mkdir(parents=True)
            build_profile_library(binary, integrated=True)
            csc = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
            source = binary / "Probe.cs"
            source.write_text(PROBE, encoding="ascii")
            exe = source.with_suffix(".exe")
            subprocess.run([csc, "/nologo", "/warnaserror+", "/platform:x64",
                            f"/addmodule:{binary / 'Collection.netmodule'}", f"/out:{exe}", source],
                           cwd=binary, creationflags=subprocess.CREATE_NO_WINDOW, check=True)
            args = []
            if os.environ.get("OPEN_BETA_ROOT") and os.environ.get("RNC_LIVE_ORIGINAL"):
                args = [Path(os.environ[name]).resolve() for name in ("OPEN_BETA_ROOT", "RNC_LIVE_ORIGINAL")]
            result = subprocess.run([exe, *args], cwd=binary, creationflags=subprocess.CREATE_NO_WINDOW,
                                    capture_output=True, text=True, timeout=420)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            if args:
                print(result.stdout)
