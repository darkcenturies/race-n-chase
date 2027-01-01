"""Verify the standalone package's native mod and registration contract."""
import base64
import hashlib
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from xml.etree import ElementTree as ET

from mods.open_beta.build import embed_registrations
from tools.open_beta.build import build_profile_library, stage_profile_inputs


PROBE = r"""
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml.Linq;
using GtaCollection;
class Probe {
    static void CheckCityPreviews() {
        const string city = "pack-beta-city", portland = "pack-portland-final";
        const string club = "luigiclubout.dff", shutter = "franksclbase.dff";
        const string col = @"data\maps\industne\industne.col";
        Func<string,string,Mod> part = (id,pack) => new Mod {
            Id=id, Name=id, RootFolder=pack==null, PackId=pack,
            Scope="GTA III Beta", DropInAssets=new Dictionary<string,string>()
        };
        var tunnel = part("loose-vehicle-af634cd05c107dc24f46",null);
        var garage = part("loose-vehicle-493c09d6b534f64d35cd",null);
        var district = part("loose-vehicle-f29251e8cba31092c0cb",city);
        var model = part("beta-fulger-portland",portland);
        var collision = part("beta-st-marks-terraces",portland);
        var mods = new List<Mod>{tunnel,garage,district,model,collision};
        tunnel.Priority = 100;
        model.Priority = 99;
        var selected = new LaunchProfile(new HashSet<string>(mods.Select(m=>m.Id)));
        var ini = RaceControl.FileName;
        File.WriteAllText(ini,"[OpenBeta.Beta.PausedMods]\n");
        var story = Collection.Editions.Single(e=>e.IsBetaStory);
        Func<string[]> members = () => CollectionModProfile.LiveMembers(story,mods,selected,city);
        File.WriteAllText("custom","custom user content");
        tunnel.DropInAssets[club] = district.DropInAssets[club] = "custom";
        garage.DropInAssets[shutter] = model.DropInAssets[shutter] = "custom";
        garage.DropInAssets[@"collision-overlays\"+col] = collision.DropInAssets[col] = "custom";
        if(members().Length!=3)throw new Exception("Absorbed custom files by folder name");
        // Optional read-only check against an installed pair of original previews.
        string lib = Environment.GetEnvironmentVariable("RNC_PREVIEW_LIBRARY");
        if(String.IsNullOrEmpty(lib))return;
        tunnel.DropInAssets[club] = district.DropInAssets[club] = Path.Combine(lib,"Luigi Tunnel Tiles",club);
        garage.DropInAssets[shutter] = Path.Combine(lib,"Story Mansion Access",shutter);
        garage.DropInAssets[@"collision-overlays\"+col] = Path.Combine(lib,@"Story Mansion Access\collision-overlays",col);
        model.DropInAssets[shutter] = Path.Combine(lib,@"City & Roads\Portland\City",shutter);
        collision.DropInAssets[col] = Path.Combine(lib,@"City & Roads\Portland\St Marks",col);
        if(members().Length!=5)throw new Exception("Missing city previews");
        district.DropInAssets[club] = "custom";
        if(members().Contains(tunnel.Id))throw new Exception("Absorbed before upgrade");
        district.DropInAssets[club] = tunnel.DropInAssets[club];
        selected.Mods.Remove(model.Id);
        if(members().Contains(garage.Id))throw new Exception("Absorbed independent choice");
        selected.Mods.Add(model.Id);
        tunnel.DropInAssets["extra.txd"]="custom";
        if(members().Contains(tunnel.Id))throw new Exception("Absorbed extra file");
        tunnel.DropInAssets.Remove("extra.txd");
        File.AppendAllLines(ini,selected.Mods);
        selected.Mods.Clear();
        if(members().Length!=5 || tunnel.Priority!=100 || model.Priority!=99)
            throw new Exception("Lost paused previews or priorities");
        var retail = Collection.CleanEditions.Single(e=>e.Engine=="re3");
        if(CollectionModProfile.LiveMembers(retail,mods,selected,city).Length!=1)
            throw new Exception("Grouped Retail previews");
    }

    static int Main(string[] args) {
        try {
            string root = Collection.Root;
            if (Path.GetFileName(root)!=".test") return 10;
            Directory.CreateDirectory(root);
            var layout = XElement.Load("manifest");
            FirstLaunch.Stage(root,layout);
            if (FirstLaunch.MissingPlugins.Count!=0 || File.Exists(Path.Combine(root,"modloader/Dynamics/example.asi")) ||
                !File.Exists(Path.Combine(root,"modloader/shared/PixelGFX/native/PixelGFX.val"))) return 1;
            string xml = Path.Combine(root, "modloader/shared/Sample/mod.xml");
            if (File.ReadAllText(xml)!="<mod />") return 2;
            File.WriteAllText(xml,"stale");
            File.Delete("modloader/Dynamics/example.asi");
            File.Delete("modloader/PixelGFX/PixelGFX.asi");
            FirstLaunch.Stage(root,layout);
            if (!FirstLaunch.MissingPlugins.SetEquals(new[]{"example","pixelgfx"}) || File.ReadAllText(xml)!="<mod />") return 3;
            string stale = Path.Combine(root,"modloader/shared/PixelGFX/mod.xml");
            File.WriteAllText(stale,"<mod />");
            var cleanLayout = new XElement(layout);
            cleanLayout.Elements("file").Where(x => ((string)x.Attribute("src")).StartsWith("modloader/PixelGFX/")).Remove();
            FirstLaunch.Stage(root,cleanLayout);
            if (!FirstLaunch.MissingPlugins.Contains("pixelgfx") || !File.Exists(stale)) return 7;
            string scm = Path.Combine(root, "data/main.scm");
            Directory.CreateDirectory(Path.GetDirectoryName(scm));
            File.WriteAllText(scm,"abcde");
            var job = new Mod { Id="beta-marty", AssetRoot=Path.Combine(root,"modloader/shared/Sample/files") };
            BetaJobs.StageScript(root,new[]{job});
            if(File.ReadAllText(scm)!="aXYde") return 4;
            try { BetaJobs.StageScript(root,new[]{job}); return 5; } catch(InvalidDataException) {}
            File.WriteAllText("modloader/Dynamics/example.asi","modified");
            try { FirstLaunch.Stage(root,layout); return 6; } catch(InvalidDataException) {}
            var clean = Collection.CleanEditions.Single(e=>e.Engine=="re3");
            var folder = Path.Combine(root,"modloader/shared/Street Musicians");
            Directory.CreateDirectory(folder);
            File.WriteAllText(Path.Combine(folder,"test.rwmodel"),"fixture");
            var musician = new Mod { Id="valkyrie-buskers", NativeFolder="valkyrie-buskers",
                LooseNative=true, AssetRoot=Path.Combine(folder,"files") };
            foreach(var value in new[]{false,true,false}) {
                var active = new HashSet<string>();
                if(value)active.Add(musician.Id);
                var handles = new List<FileStream>();
                Collection.StageClassicSwitches(root,clean,new List<Mod>{musician},active,
                    new Dictionary<string,string>(),handles,new Dictionary<string,string[]>());
                foreach(var f in handles)f.Dispose();
                var row=File.ReadAllLines(Path.Combine(root,"collection-appearance.txt")).Single().Split('\t');
                if(row[0]!=musician.Id || row[1]!=(value?"1":"0") || !File.Exists(Path.Combine(root,row[2])))return 7;
            }
            // A saved choice must not feed its entire internal scope to the
            // recursive loader. Exercise real preparation with inert fixtures.
            if(Collection.ClassicNeedsMount(new[]{musician}) || Collection.ClassicNeedsMount(new Mod[0]))return 11;
            string runtime=Path.Combine(root,@"runtime\re3\modloader\.data\plugins\gta3");
            Directory.CreateDirectory(runtime);
            File.WriteAllText(Path.Combine(runtime,"std.stream.dll"),"inert");
            string baseline=Path.Combine(root,@"shared\GTA III\data");
            Directory.CreateDirectory(baseline);
            File.WriteAllText(Path.Combine(baseline,"timecyc.dat"),"original");
            var library = new List<Mod>();
            foreach(var name in new[]{"first","second"}) {
                string path=Path.Combine(root,@"modloader\GTA III Beta",name,"files");
                Directory.CreateDirectory(Path.Combine(path,"data"));
                File.WriteAllText(Path.Combine(path,@"data\timecyc.dat"),name);
                library.Add(new Mod {Id=name,Name=name,AssetRoot=path,NativeFeature="",NativeFolder="",GameVariant="",Dependencies=new string[0]});
            }
            var start=typeof(Collection).GetMethod("StartGame",System.Reflection.BindingFlags.NonPublic|System.Reflection.BindingFlags.Static);
            foreach(var pick in new[]{library[0],library[1],library[0]}) {
                var active = new List<Mod>{pick};
                var selection = new LaunchProfile(new HashSet<string>{pick.Id});
                if(!Collection.ClassicNeedsMount(active))return 12;
                var code=(int)start.Invoke(null,new object[]{clean,library,active,selection,false,false,false,null,true,false});
                string stage=Path.Combine(root,@".cache\Classic");
                if(code!=0 || File.ReadAllText(Path.Combine(stage,@"data\timecyc.dat"))!=pick.Name ||
                    Directory.Exists(Path.Combine(stage,@"modloader\GTA III Beta")))return 13;
            }
            if(File.ReadAllText(Path.Combine(baseline,"timecyc.dat"))!="original")return 14;
            CheckCityPreviews();
            return 0;
        } catch(Exception e) { Console.Error.WriteLine(e); return 8; }
    }
}
"""


class RegistrationTest(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows .NET Framework")
    def test_metadata_scm_and_standby(self):
        with TemporaryDirectory() as temp:
            root = Path(temp)
            layout = ET.Element("layout")
            ET.SubElement(layout, "mod", name="Sample")
            payload = b"fixture"
            plugin = "modloader/Dynamics/example.asi"
            (root / plugin).parent.mkdir(parents=True)
            (root / plugin).write_bytes(payload)
            ET.SubElement(layout, "native", path=plugin, id="example", sha=hashlib.sha256(payload).hexdigest())
            pixel = "modloader/PixelGFX/PixelGFX.asi"
            (root / pixel).parent.mkdir(parents=True)
            (root / pixel).write_bytes(payload)
            ET.SubElement(layout, "file", path="modloader/shared/PixelGFX/native/PixelGFX.val", src=pixel,
                          sha=hashlib.sha256(payload).hexdigest())
            story = ET.Element("story")
            block = ET.SubElement(story, "block", offset="1", sha256=hashlib.sha256(b"bc").hexdigest())
            block.text = base64.b64encode(b"XY").decode()
            for name, data in [("mod.xml", b"<mod />"),
                               ("files/collection-live/beta-marty/story.xml", ET.tostring(story))]:
                source = "modloader/Sample/" + name
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
                ET.SubElement(layout, "file", path="modloader/shared/Sample/" + name,
                              src=source, sha=hashlib.sha256(data).hexdigest())
            for original in embed_registrations(root, layout):
                original.unlink()
            self.assertFalse(list(root.rglob("*.xml")))
            ET.ElementTree(layout).write(root / "manifest")
            stage_profile_inputs(root)
            build_profile_library(root, integrated=True, standalone=True)
            csc = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
            probe = root / "Probe.cs"
            probe.write_text(PROBE, encoding="ascii")
            exe = probe.with_suffix(".exe")
            subprocess.run([csc, "/nologo", "/warnaserror+", "/platform:x64",
                            f"/addmodule:{root / 'Collection.netmodule'}", f"/out:{exe}", probe],
                           cwd=root, creationflags=subprocess.CREATE_NO_WINDOW, check=True)
            result = subprocess.run([exe, "--test", "fixture", "verify"], cwd=root,
                                    creationflags=subprocess.CREATE_NO_WINDOW, capture_output=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stderr)
