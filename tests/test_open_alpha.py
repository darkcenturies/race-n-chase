"""Run the actual managed profile resolver without starting the game."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tools.open_beta.build import build_profile_library


PROBE = r"""
using System;
using System.IO;
using System.Linq;
using System.Xml.Linq;
using System.Collections.Generic;
using GtaCollection;

class AlphaProfiles {
    static void Check(bool ok) { if (!ok) throw new Exception("Open Alpha profile check failed"); }
    static void Reject(string xml) {
        try { FirstLaunch.SelectPack(XElement.Parse(xml), "--alpha"); }
        catch (InvalidDataException) { return; }
        throw new Exception("Accepted invalid pack");
    }
    static void Main(string[] args) {
        var map = XElement.Load("layout.xml");
        Reject("<layout/>");
        Reject("<layout><open-alpha story='retail'><include id='masks-campaign' enabled='true'/>" +
               "<include id='g2k-story'/></open-alpha></layout>");
        Reject("<layout><open-alpha story='retail'><include id='masks-campaign' enabled='true'/>" +
               "<file path='modloader/shared/Trainer/trainer-re3.dll'/></open-alpha></layout>");
        foreach (var other in new[] {"--stock", "--demo", "--story", "--preset"}) {
            FirstLaunch.SelectPack(map, other);
            Check(FirstLaunch.AlphaMods == null && map.Elements("metadata").Count() == 2);
        }
        Check(FirstLaunch.Cache(args) != FirstLaunch.Cache(new[] {"--story", "--test", "base", "prepare"}));
        Check(FirstLaunch.Cache(args).EndsWith(".test-alpha"));
        Check(FirstLaunch.Cache(new[] {"--alpha"}).EndsWith("Open Alpha"));
        FirstLaunch.SelectPack(map, "--alpha");
        var root = Collection.Root;
        Directory.CreateDirectory(root);
        Directory.CreateDirectory("modloader");
        FirstLaunch.Stage(root, map);
        var edition = Collection.Editions.Single(e => e.Name == "GTA 2000");
        var mods = Collection.Discover(edition, root);
        Check(mods.Count == 3 && !mods.Any(m => m.Id == "iii-beta-demo"));
        var profile = Collection.ReadProfile(edition, mods, false);
        var active = Collection.Resolve(edition, mods, profile.Mods);
        Check(profile.Mods.SetEquals(new[] {"masks-campaign", "extended-manual-reload"}));
        var world = active.Single(m => m.Id == NativeGta2000.Campaign);
        var files = new Dictionary<string,string>();
        foreach (string path in new[] {@"data\main.scm", @"anim\cuts.img", @"anim\cuts.dir"}) {
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            File.WriteAllText(path, "retail");
            files[path] = "wrong";
        }
        NativeGta2000.SelectRetailStory(".", world, files);
        Check(files.Count == 4 && files.Values.All(f => File.ReadAllText(f) == "retail"));
        Check(files[@"data\main.scm"] == files[@"modloader\valkyrie-base\world\data\main.scm"]);
        profile.Mods.Remove("extended-manual-reload");
        Collection.SaveProfile(edition, mods, profile);
        Check(Collection.ReadProfile(edition, mods, false).Mods.SetEquals(new[] {"masks-campaign"}));
    }
}
"""


@unittest.skipUnless(os.name == "nt", "Windows .NET Framework")
class OpenAlpha(unittest.TestCase):
    def test_isolated_retail_profile(self):
        import base64
        from hashlib import sha256
        from xml.etree import ElementTree as ET
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            layout = ET.Element("layout")
            pack = ET.SubElement(layout, "open-alpha", story="retail")
            for key, scope, attrs in [
                ("masks-campaign", "GTA 2000", dict(feature="masks-campaign", saveVariant="masks-campaign",
                                                    nativeFolder="valkyrie-base")),
                ("extended-manual-reload", "shared", dict(feature="manual-reload")),
                ("valkyrie-vehicle-deformation", "GTA 2000", dict(nativeFolder="valkyrie-vehicle-deformation")),
                ("iii-beta-demo", "GTA III Beta", dict(feature="iii-beta-demo", saveVariant="iii-beta-demo")),
            ]:
                if key != "iii-beta-demo":
                    ET.SubElement(pack, "include", id=key, enabled=str(key != "valkyrie-vehicle-deformation").lower())
                folder = f"modloader/{scope}/{key}"
                layer = pack if scope == "GTA 2000" else layout
                ET.SubElement(layer, "directory", path=folder + "/native")
                xml = ET.tostring(ET.Element("mod", id=key, engines="re3", name=key, schema="1", **attrs))
                ET.SubElement(layer, "metadata", path=folder + "/mod.xml",
                              sha=sha256(xml).hexdigest()).text = base64.b64encode(xml).decode()
            ET.ElementTree(layout).write(root / "layout.xml")
            build_profile_library(root, integrated=True, standalone=True)
            probe = root / "AlphaProfiles.cs"
            probe.write_text(PROBE, encoding="ascii")
            csc = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
            subprocess.run([csc, "/nologo", "/warnaserror+", "/platform:x64", "/reference:System.Xml.Linq.dll",
                            "/addmodule:Collection.netmodule", probe], cwd=root, check=True)
            subprocess.run([root / "AlphaProfiles.exe", "--alpha", "--test", "base", "prepare"],
                           cwd=root, check=True, timeout=15, creationflags=subprocess.CREATE_NO_WINDOW)
