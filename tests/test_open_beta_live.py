"""Offline contracts for the integrated III Beta player and file priority resolver.

The managed probe uses a temporary linked profile. Native checks exercise the
staged CMake sources without building a game or reporting a gameplay result.
"""
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory
import unittest

from tests.engine import staged


SOURCE = Path(__file__).resolve().parents[1] / "mods/open_beta"


def source(name):
    return (SOURCE / name).read_text(encoding="utf-8")


PROFILE_PROBE = r"""
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using GtaCollection;

class Probe {
    static void Check(bool ok, string message) {
        if (!ok) throw new Exception(message);
    }
    static Mod Part(string id, params string[] dependencies) {
        return new Mod { Id=id, Name=id, Scope="GTA III Beta", GameVariant="", Dependencies=dependencies };
    }
    static void Reject(Action operation) {
        try { operation(); }
        catch (InvalidDataException) { return; }
        catch (IOException) { return; }
        throw new Exception("Invalid live operation accepted");
    }
    static void CheckEffects(string scratch, Edition edition, string ini) {
        var saved = File.ReadAllBytes(ini);
        const string initial = "[Profiles.Beta.IncludeMods]\ne3-particles\ne3-water\ne3-lit-tiles\n" +
            "beta-no-light-streaks\ne3-ambient-occlusion\n" +
            "[Profiles.Beta.PausedMods]\ne3-colour-filter\ne3-light-glows\n" +
            "[Profiles.Demo.Config]\nParents=Beta\n[Profiles.Story.Config]\nParents=Beta\n";
        string[] ids = { "e3-weather", "e3-colour-filter", "e3-light-glows", "e3-lit-tiles",
                         "beta-no-light-streaks", "e3-ambient-occlusion" };
        var parts = ids.Concat(new [] { "e3-particles", "e3-water", "alpha-weather" })
            .Select(id => Part(id)).ToList();
        try {
            var weather = new List<Mod> { Part("beta-portland-finishes"), Part("e3-weather"), Part("alpha-weather") };
            const string priorities = "[Profiles.Beta.Priority]\nbeta-portland-finishes=99\n";
            File.WriteAllText(ini, initial + priorities + "e3-weather=72\n");
            ModPriorities.Load(edition, weather);
            Check(weather[1].Priority == 72, "explicit weather priority lost");
            File.WriteAllText(ini, initial + priorities);
            ModPriorities.Load(edition, weather);
            Check(weather[1].Priority == 50 && weather[2].Priority == 50, "hidden priority override");
            var station = Part("torrington-early-hq");
            station.AssetRoot = Path.Combine(scratch, "Torrington Police Headquarters", "files");
            var block = new List<Mod> { station, weather[0], Part("beta-mixed-lighting") };
            foreach (var choice in new[] { "", "torrington-early-hq=0", "torrington-early-hq=50",
                                          "Torrington Police Headquarters=72" }) {
                var legacy = initial + priorities + "beta-mixed-lighting=85\n" + choice;
                File.WriteAllText(ini, legacy);
                ModPriorities.Load(edition, block);
                Check(station.Priority == (choice == "" ? 100 : int.Parse(choice.Split('=')[1])),
                      "wrong station priority for " + choice);
                Check(File.ReadAllText(ini) == legacy, "station fallback rewrote user settings");
                if (choice == "") Check(ModPriorities.Wins(station, block[1]) &&
                    ModPriorities.Wins(station, block[2]), "incomplete station override");
            }
            File.WriteAllText(ini, initial + priorities);
            var profile = Collection.ReadProfile(edition, parts, true);
            CollectionModProfile.Stage(scratch, edition, parts, profile);
            var rows = File.ReadLines(Path.Combine(scratch, "collection-mod-catalog.txt"))
                .Where(line => line.StartsWith("mod\t")).Select(line => line.Split('\t'))
                .ToDictionary(row => row[1], row => row[2] == "1");
            Check(rows.Count == ids.Length + 1 && rows["pack-beta-world"], "unexpected world rows");
            foreach (var id in ids)
                Check(rows[id] == profile.Mods.Contains(id), "wrong initial effect state: " + id);
            var switches = new HashSet<string>(rows.Where(pair => pair.Value).Select(pair => pair.Key));
            var receipt = Path.Combine(scratch, "collection-mod-changes.txt");
            foreach (var id in ids) {
                var want = new HashSet<string>(profile.Mods);
                if (!switches.Remove(id)) switches.Add(id);
                if (!want.Remove(id)) want.Add(id);
                File.WriteAllLines(receipt, switches.Concat(new [] { "# complete" }));
                var preview = CollectionModProfile.MenuSelection(scratch, edition, parts, profile);
                Check(preview.Mods.SetEquals(want), "preview changed another effect: " + id);
                Check(CollectionModProfile.Commit(scratch, edition, parts), "missing effect receipt");
                profile = Collection.ReadProfile(edition, parts, true);
                Check(profile.Mods.SetEquals(want), "save changed another effect: " + id);
                var sibling = Collection.Editions.Single(e => e.ContentPreset == "GTA III Beta" && e != edition);
                Check(Collection.ReadProfile(sibling, parts, true).Mods.SetEquals(want), "sibling lost effect: " + id);
            }
            foreach (int priority in new [] { 73, 0, 100, 50 }) {
                switches.Add("e3-weather");
                var weatherMod = parts.Single(m => m.Id == "e3-weather");
                int before = weatherMod.Priority;
                File.WriteAllLines(receipt, switches.Concat(new [] { "# priority\te3-weather\t" + priority, "# complete" }));
                CollectionModProfile.MenuSelection(scratch, edition, parts, profile);
                Check(weatherMod.Priority == before, "preview changed priority");
                CollectionModProfile.Commit(scratch, edition, parts);
                var other = Collection.Editions.Single(e => e.ContentPreset == "GTA III Beta" && e != edition);
                ModPriorities.Load(other, parts);
                profile = Collection.ReadProfile(other, parts, true);
                Check(weatherMod.Priority == priority && profile.Mods.Contains("e3-weather") == (priority != 0),
                      "priority did not persist across shortcuts");
            }
            var prior = File.ReadAllText(ini);
            foreach (var edit in new [] { "e3-weather\t101", "e3-weather\t-1", "unknown\t50", "e3-weather\t3\n# priority\te3-weather\t4" }) {
                File.WriteAllLines(receipt, switches.Concat(new [] { "# priority\t" + edit, "# complete" }));
                Reject(() => CollectionModProfile.Commit(scratch, edition, parts));
                Check(File.ReadAllText(ini) == prior, "bad priority modified settings");
            }
            switches.Remove("pack-beta-world");
            File.WriteAllLines(receipt, switches.Concat(new [] { "# complete" }));
            Check(CollectionModProfile.MenuSelection(scratch, edition, parts, profile).Mods.SetEquals(switches),
                "removing water and particles changed separate effects");
        } finally { File.WriteAllBytes(ini, saved); }
    }
    static void CheckCity(string scratch, Edition edition, string ini) {
        const string casino = "loose-vehicle-234eb051e35f5d47fbd7";
        const string legacy = "loose-vehicle-feb628078d9fbd6a89db";
        const string city = "pack-beta-city";
        var saved = File.ReadAllBytes(ini);
        var selected = new [] { "beta-fulger-portland", "beta-mixed-lighting", casino,
            "beta-portland-finishes", "beta-bedford-avenue-e3", "beta-campus-ground", legacy };
        var parts = selected.Concat(new [] { "beta-chinatown-green", "pixelgfx", "beta-twin-towers",
            "e3-bare-staunton", "beta-no-vegetation", "g2k-beta-catalina" }).Select(id => Part(id)).ToList();
        var receipt = Path.Combine(scratch, "collection-mod-changes.txt");
        try {
            File.WriteAllText(ini, "[Profiles.Beta.IncludeMods]\n" + String.Join("\n", selected) +
                "\npixelgfx\nbeta-twin-towers\n[Profiles.Beta.PausedMods]\nbeta-chinatown-green\n" +
                "[Profiles.Demo.Config]\nParents=Beta\n[Profiles.Story.Config]\nParents=Beta\n");
            var profile = Collection.ReadProfile(edition, parts, true);
            Check(profile.Mods.SetEquals(selected), "retired content still active");
            CollectionModProfile.Stage(scratch, edition, parts, profile);
            var menu = File.ReadLines(Path.Combine(scratch, "collection-mod-catalog.txt"))
                .Where(line => line.StartsWith("mod\t")).Select(line => line.Split('\t')).ToArray();
            Check(menu.Length == 2 && menu.Any(row => row[1] == city && row.Contains("City & Roads"))
                  && menu.Any(row => row[1] == "beta-menu-colours"), "unexpected map or legacy rows");
            File.WriteAllText(receipt, "beta-menu-colours\n# complete\n");
            Check(CollectionModProfile.Commit(scratch, edition, parts), "missing city receipt");
            Check(Collection.ReadProfile(edition, parts, true).Mods.SetEquals(new [] { legacy }),
                "map removal changed menu palette or kept city resources");
            File.WriteAllText(receipt, city + "\nbeta-menu-colours\n# complete\n");
            Check(CollectionModProfile.Commit(scratch, edition, parts), "missing city restore");
            foreach (var target in Collection.Editions.Where(e => e.ContentPreset == "GTA III Beta"))
                Check(Collection.ReadProfile(target, parts, true).Mods.SetEquals(selected),
                    "restoring city lost saved alternatives or changed sibling");
        } finally { File.WriteAllBytes(ini, saved); }
    }
    static void CheckProviders(string session) {
        const string key = @"data\timecyc.dat";
        var files = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var source = Path.Combine(Collection.Root, "timecyc.dat");
        File.WriteAllText(source, "base");
        files.Add(key, source);
        files.Add("gta3.exe", source);
        var city = Part("city");
        var weather = Part("weather");
        var both = new [] { weather, city };
        foreach (var m in both) {
            var path = Path.Combine(Collection.Root, m.Id + ".dat");
            File.WriteAllText(path, m.Id);
            m.DropInAssets = new Dictionary<string,string> { {key, path} };
        }
        Func<string> read = () => {
            var dir = DirectBeta.ResolveFiles(session, "e3-weather", files, both, true, null);
            Check(Directory.GetFiles(dir, "*", SearchOption.AllDirectories).Length == 1, "staged unrelated files");
            var game = Collection.Editions.Single(e => e.IsBetaStory);
            var startup = Path.Combine(session, key);
            Directory.CreateDirectory(Path.GetDirectoryName(startup));
            File.Copy(source, startup, true);
            foreach (var group in ModPriorities.Ordered(both).GroupBy(m => m.Priority))
                DropInMods.Apply(session, game, false, false, files.Keys, group.ToList(),
                    new Dictionary<string, Mod>(), new HashSet<string>(), null, new List<FileStream>());
            var winner = File.ReadAllText(Path.Combine(dir, key));
            Check(winner == File.ReadAllText(startup), "startup and live winners differ");
            return winner;
        };
        city.Priority = 99;
        weather.Priority = 100;
        Check(read() == "weather", "weather winner");
        weather.Priority = 72;
        Check(read() == "city", "manual priority lost");
        weather.Priority = 99;
        Check(read() == "weather" && ModPriorities.Wins(weather, city), "folder tie");
        weather.DropInAssets = new Dictionary<string,string> { {"timecyc.dat", weather.DropInAssets[key]} };
        Check(read() == "weather", "bare filename failed to override the mounted path");
        weather.Priority = 0;
        Check(read() == "city", "priority zero");
        city.Priority = 0;
        Check(read() == "base" && File.ReadAllText(source) == "base", "base fallback");
        Reject(() => DirectBeta.ResolveFiles(session, "../unknown", files, both, true, null));
        Reject(() => new BetaMount(session, null));
    }
    static int Main(string[] args) {
        try { Run(args); return 0; }
        catch (Exception e) { Console.Error.WriteLine(e); return 1; }
    }
    static void Run(string[] args) {
        Check(Collection.Root == args[0], "probe escaped the synthetic root");
        {
            string mount = Path.Combine(Collection.Root, "relaunch");
            string files = Directory.CreateDirectory(Path.Combine(mount, "userfiles")).FullName;
            File.WriteAllText(Path.Combine(mount, ".beta-mount"), "Collection Beta mount 1");
            File.WriteAllText(Path.Combine(files, "graphics-backend.log"), "Native Direct3D 9");
            new BetaMount(mount, null);
            string save = Path.Combine(files, "GTA3sf1.b");
            File.WriteAllText(save, "preserve");
            Reject(() => new BetaMount(mount, null));
            Check(File.ReadAllText(save) == "preserve", "unexpected save lost");
        }
        {
            var cleanGame = Collection.CleanEditions.Single(e => e.Engine == "re3");
            var beta = Collection.Editions.Single(e => e.IsBetaStory);
            // Older packs can leave a sibling library in the cache after an upgrade.
            var old = Path.Combine(Collection.Root, "old-cache");
            var child = Directory.CreateDirectory(Path.Combine(old, "modloader", "Old pack", "Child")).FullName;
            File.WriteAllText(Path.Combine(child, "mod.xml"), "<mod/>");
            File.WriteAllText(Path.Combine(child, "model.dff"), "fixture");
            var loose = Directory.CreateDirectory(Path.Combine(old, "modloader", "My model")).FullName;
            File.WriteAllText(Path.Combine(loose, "model.dff"), "fixture");
            foreach (var owner in new[] {cleanGame, beta}) {
                var discoveredRoots = Collection.Discover(owner, old).Where(m => m.RootFolder).Select(m => m.Name);
                Check(discoveredRoots.SequenceEqual(new[]{"My model"}), "stale mod library or lost loose mod");
            }
            var custom = Directory.CreateDirectory(Path.Combine(Collection.Root, "defaults")).FullName;
            var session = Directory.CreateDirectory(Path.Combine(Collection.Root, "session")).FullName;
            var profileIni = Path.Combine(custom, "features.ini");
            var sessionIni = Path.Combine(session, "features.ini");
            Collection.StageCleanFeatures(beta, false, custom, session);
            Check(!File.Exists(profileIni) && !File.Exists(sessionIni), "Open Beta inherited clean options");
            Collection.StageCleanFeatures(cleanGame, false, custom, session);
            var defaults = File.ReadAllText(sessionIni);
            Check(defaults == File.ReadAllText(profileIni) && defaults.Contains("HealthRegenerationUpToHalf=1")
                  && defaults.Contains("EnableDistantLights=1"), "wrong Extended defaults");
            const string partial = "[Features]\nHealthRegenerationUpToHalf=0\n";
            File.WriteAllText(profileIni, partial);
            File.Delete(sessionIni);
            Collection.StageCleanFeatures(cleanGame, false, custom, session);
            Check(File.ReadAllText(sessionIni).EndsWith(partial) && File.ReadAllText(profileIni) == partial,
                  "lost explicit off selection");
            File.WriteAllText(sessionIni, "mod-owned");
            Collection.StageCleanFeatures(cleanGame, false, custom, session);
            Check(File.ReadAllText(sessionIni) == "mod-owned", "overwrote a mod");
        }
        var ini = Path.Combine(Collection.Root, "profiles", "Beta.ini");
        Directory.CreateDirectory(Path.GetDirectoryName(ini));
        const string saved = "[Profiles.Beta.IncludeMods]\nbeta-radios-lite\n" +
            "[Profiles.Beta.PausedMods]\nbeta-sideways-hand\n" +
            "[Profiles.Demo.Config]\nParents=Beta\n[Profiles.Story.Config]\nParents=Beta\n";
        File.WriteAllText(ini, saved);
        var wheels = new List<Mod> { Part("dark-wheels"), Part("sport-rims") };
        foreach (var e in Collection.Editions.Where(item => item.ContentPreset == "GTA III Beta")) {
            File.WriteAllText(ini, saved.Replace("beta-radios-lite", "sport-rims\ndark-wheels"));
            var wheelProfile = PortableBeta.Selection(e, wheels, true);
            Check(wheelProfile.HasNewDropIns && wheelProfile.Mods.SetEquals(new [] { "sport-rims" }),
                  "legacy wheel preset did not migrate");
            PortableBeta.Save(e, wheelProfile.Mods, wheels);
            Check(PortableBeta.PausedParts(e).SetEquals(new [] { "dark-wheels", "beta-sideways-hand" }),
                  "wheel migration lost paused components");
            Check(!PortableBeta.Selection(e, wheels, true).HasNewDropIns, "wheel migration repeated");
            wheelProfile.Mods.Add("dark-wheels");
            PortableBeta.Save(e, wheelProfile.Mods, wheels, (paused, storyIds, pausedIds) => paused.Remove("dark-wheels"));
            Check(PortableBeta.Selection(e, wheels, true).Mods.SetEquals(wheelProfile.Mods),
                  "explicit rim choice lost after migration");
        }
        File.WriteAllText(ini, saved);
        var menuOverlay = Part(Collection.BetaMenuColours);
        var otherFolder = Part("other-folder");
        menuOverlay.AutoEnableDropIn = otherFolder.AutoEnableDropIn = true;
        var folders = new List<Mod> { menuOverlay, otherFolder };
        foreach (var e in Collection.Editions.Where(item => item.ContentPreset == "GTA III Beta")) {
            var defaults = PortableBeta.Selection(e, folders, true).Mods;
            Check(defaults.SetEquals(new [] { otherFolder.Id }), "new menu overlay enabled itself");
            defaults.Add(menuOverlay.Id);
            PortableBeta.Save(e, defaults, folders);
            Check(PortableBeta.Selection(e, folders, true).Mods.SetEquals(defaults), "explicit menu choice lost");
            File.WriteAllText(ini, saved);
        }
        var story = Collection.Editions.Single(e => e.IsBetaStory);
        var delivery = Collection.ContentEdition(Collection.Editions.Single(e => e.Name == "GTA III Beta"));
        Check(delivery == story, "shortcuts resolved to different content");
        const string reload = "extended-manual-reload";
        var sample = new List<Mod> { Part(reload), Part("beta-darkel") };
        File.WriteAllText(ini, saved + "[Profiles.Demo.IncludeMods]\n" + reload + "\n");
        Check(!PortableBeta.Selection(delivery, sample, true).Mods.Contains(reload),
              "legacy shortcut overrode the disabled Story setting");
        File.WriteAllText(ini, saved + "[Profiles.Story.IncludeMods]\nbeta-darkel\n" + reload + "\n");
        var choices = PortableBeta.Selection(delivery, sample, true).Mods;
        Check(choices.Remove(reload) && choices.Contains("beta-darkel"), "lost existing Story selections");
        PortableBeta.Save(delivery, choices, sample);
        Check(PortableBeta.Selection(story, sample, true).Mods.SetEquals(choices), "reload off not shared");
        choices.Add(reload);
        PortableBeta.Save(story, choices, sample);
        Check(PortableBeta.Selection(delivery, sample, true).Mods.SetEquals(choices), "reload on not shared");
        var logo = Part("e3-logo");
        logo.DefaultEnabled = true;
        sample.Add(logo);
        var upgraded = PortableBeta.Selection(story, sample, true);
        Check(upgraded.HasNewDropIns && upgraded.Mods.Remove(logo.Id) && upgraded.Mods.SetEquals(choices),
              "upgrading Story must add only the gameplay logo");
        PortableBeta.Save(story, upgraded.Mods, sample);
        Check(PortableBeta.Selection(delivery, sample, true).Mods.SetEquals(choices),
              "switching shortcuts re-enabled a disabled logo");
        File.WriteAllText(ini, saved + "[Profiles.Story.PausedMods]\ne3-logo\n");
        Check(!PortableBeta.Selection(story, sample, true).Mods.Contains(logo.Id), "paused logo enabled itself");
        if (args.Length == 4) {
            File.Copy(args[2], ini, true);
            File.Copy(Path.Combine(args[1], "runtime", "bundled-mods.xml"),
                      Path.Combine(Collection.Root, "runtime", "bundled-mods.xml"));
            var clean = Collection.CleanEditions.Single(e => e.Engine == "re3");
            var framework = Collection.Discover(clean, args[1]);
            Check(framework.Any(m => m.Id == reload) && framework.Any(m => m.Id == "fusionfix-re3") &&
                  framework.Any(m => m.Id == "beta-pager") && framework.Any(m => m.Id == "beta-darkel"), "clean mod loader catalog");
            var empty = Collection.ReadProfile(clean, framework, false);
            Check(empty.Mods.Count == 0, "clean defaults");
            empty.Mods.Add(reload);
            Collection.SaveProfile(clean, framework, empty);
            Check(Collection.ReadProfile(clean, framework, false).Mods.SetEquals(new[]{reload}), "clean persistence");
            empty.Mods.Clear();
            Collection.SaveProfile(clean, framework, empty);
            Check(Collection.ReadProfile(clean, framework, false).Mods.Count == 0, "clean restore");
            string[] previous = null;
            foreach (var launch in Collection.Editions.Where(e => e.ContentPreset == "GTA III Beta")) {
                var content = Collection.ContentEdition(launch);
                var mods = Collection.Discover(content, args[1]);
                ModPriorities.Load(content, mods);
                var selection = Collection.ReadProfile(content, mods, false);
                var enabled = Collection.Resolve(content, mods, selection.Mods).Select(m => m.Id).ToArray();
                Check(enabled.Contains(reload) && enabled.Contains("beta-darkel") &&
                      !enabled.Contains("iii-beta-demo"), "wrong common selection");
                string stage = Path.Combine(Collection.Root, "catalogue", launch.Name);
                Directory.CreateDirectory(stage);
                DirectBeta.Verify = true;
                Environment.SetEnvironmentVariable("BETA_LIVE_CHECK", "1");
                CollectionModProfile.Stage(stage, content, mods, selection);
                DirectBeta.Verify = false;
                Environment.SetEnvironmentVariable("BETA_LIVE_CHECK", null);
                var menu = File.ReadAllLines(Path.Combine(stage, "collection-mod-catalog.txt"));
                var owners = File.ReadAllLines(Path.Combine(stage, "verify-owners.txt"))
                    .Select(line => line.Split('\t')).ToDictionary(fields => fields[1], fields => fields[0]);
                Check(new HashSet<string>(owners.Values).SetEquals(menu.Where(line =>
                    line.StartsWith("mod\t")).Select(line => line.Split('\t')[1])), "missing switch ownership");
                var ids = menu.Where(line => line.StartsWith("mod\t")).Select(line => line.Split('\t')[1]).ToArray();
                Check(!ids.Contains("vehicle-dynamics"), "retired provider still visible");
                Check(ids.Length == int.Parse(args[3]), "wrong menu size: " + string.Join(", ", ids));
                Check(menu.Count(line => line.StartsWith("priority\t")) == int.Parse(args[3]), "missing priority rows");
                Check(menu.Contains("priority\te3-weather\t100") &&
                      mods.Single(m => m.Id == "beta-campus-heights").Priority > mods.Single(m => m.Id == "beta-story-cars").Priority,
                      "timecycle or script conflict");
                Check(menu.Contains("mod\tbeta-menu-colours\t0\tBeta Menu Colours") &&
                      !enabled.Contains(Collection.BetaMenuColours), "coloured menu should start off");
                Check(enabled.Contains("e3-hud") && menu.Any(row => row.StartsWith("mod\te3-hud\t1\t")),
                      "Beta HUD should start on for both shortcuts");
                Check(enabled.Contains("e3-logo") && menu.Contains("mod\te3-logo\t1\tE3 GTA III Logo") &&
                      owners["e3-logo"] == "e3-logo", "logo must be independent of the booth mission and loading screens");
                Check(!enabled.Contains("e3-fonts") && menu.Contains("mod\te3-fonts\t0\tBasic Money Font"),
                      "Basic Money Font should stay opt-in");
                var current = menu.Concat(enabled).ToArray();
                Check(previous == null || previous.SequenceEqual(current), "different enabled mods or menus");
                previous = current;
                var other = launch == story ? delivery : story;
                var rows = menu.Where(line => line.StartsWith("mod\t")).Select(line => line.Split('\t'));
                var switches = new HashSet<string>(rows.Where(row => row[2] == "1").Select(row => row[1]));
                var changes = Path.Combine(stage, "collection-mod-changes.txt");
                foreach (var row in rows) {
                    var changed = new HashSet<string>(switches);
                    if (!changed.Remove(row[1])) changed.Add(row[1]);
                    File.WriteAllLines(changes, changed.Concat(new [] { "# complete" }));
                    Check(CollectionModProfile.Commit(stage, content, mods), "missing edit " + row[1]);
                    var readback = Collection.ReadProfile(other, mods, false);
                    CollectionModProfile.Stage(stage, other, mods, readback);
                    var actual = File.ReadAllLines(Path.Combine(stage, "collection-mod-catalog.txt"))
                        .Where(line => line.StartsWith("mod\t")).Select(line => line.Split('\t'))
                        .Where(fields => fields[2] == "1").Select(fields => fields[1]);
                    Check(changed.SetEquals(actual), "switch did not carry over: " + row[1]);
                    File.WriteAllLines(changes, switches.Concat(new [] { "# complete" }));
                    Check(CollectionModProfile.Commit(stage, other, mods), "missing reset " + row[1]);
                    Check(selection.Mods.SetEquals(Collection.ReadProfile(content, mods, false).Mods),
                          "different components after restore: " + row[1]);
                }
                var presetBytes = File.ReadAllBytes(ini);
                try {
                    // Edit every row, including packs whose members initially use different priorities.
                    var overrides = rows.Select((row, i) => "# priority\t" + row[1] + "\t" + (i + 1)).ToArray();
                    File.WriteAllLines(changes, switches.Concat(overrides).Concat(new[] { "# complete" }));
                    Check(CollectionModProfile.Commit(stage, content, mods), "priority receipt");
                    var sibling = Collection.ContentEdition(other);
                    var reread = Collection.Discover(sibling, args[1]);
                    var restored = Collection.ReadProfile(sibling, reread, false);
                    CollectionModProfile.Stage(stage, sibling, reread, restored);
                    var after = File.ReadAllLines(Path.Combine(stage, "collection-mod-catalog.txt"));
                    Check(overrides.All(o => after.Contains(o.Substring(2))), "lost priority in other shortcut");
                    Check(restored.Mods.SetEquals(selection.Mods), "priority changed the selection");
                } finally { File.WriteAllBytes(ini, presetBytes); ModPriorities.Load(content, mods); }
                if (launch != content) {
                    Directory.CreateDirectory(Path.Combine(stage, "data"));
                    Directory.CreateDirectory(Path.Combine(stage, "TEXT"));
                    var mission = mods.Single(m => m.Id == "iii-beta-demo").AssetRoot;
                    string script = Path.Combine(stage, "data", "main.scm");
                    File.WriteAllText(script, "campaign");
                    var dialogue = Path.Combine(mods.Single(m => m.Id == "beta-ps2-dialogue").AssetRoot,
                                                "TEXT", "american.gxt");
                    var text = Path.Combine(stage, "TEXT", "american.gxt");
                    File.Copy(dialogue, text);
                    BetaJobs.StageDelivery(stage, mission);
                    Check(System.Text.Encoding.ASCII.GetString(File.ReadAllBytes(text)).Contains("E3PASS"),
                          "missing completion message");
                    Check(new FileInfo(script).Length == 1332, "wrong delivery script");
                }
            }
            File.Delete(Path.Combine(Collection.Root, "runtime", "bundled-mods.xml"));
        }
        File.WriteAllText(ini, saved);
        foreach (var edition in Collection.Editions.Where(e => e.ContentPreset == "GTA III Beta")) {
            string scratch = Path.Combine(Collection.Root, ".cache", "Beta", edition.IsBetaStory ? "Story" : "Demo");
            Directory.CreateDirectory(scratch);
            CheckProviders(scratch);
            CheckEffects(scratch, edition, ini);
            CheckCity(scratch, edition, ini);
            var parts = new List<Mod> { Part("beta-radios-lite"), Part("beta-police-radio"),
                Part("beta-sideways-hand"), Part("beta-gang-sprint"), Part("city"),
                Part("street", "city"), Part("shop", "street") };
            if (edition.IsBetaStory) parts.Add(Part("beta-ps2-dialogue"));
            var initial = new LaunchProfile(new HashSet<string> { "beta-radios-lite" });
            var receipt = Path.Combine(scratch, "collection-mod-changes.txt");
            Func<string, LaunchProfile> preview = rows => {
                File.WriteAllText(receipt, rows);
                return CollectionModProfile.MenuSelection(scratch, edition, parts, initial);
            };
            Reject(() => preview("pack-beta-audio\n"));
            Reject(() => preview("unknown-pack\n# complete\n"));
            Check(preview("# complete\n").Mods.Count == 0, "could not disable all packs");
            Check(preview("pack-beta-animations\n# complete\n").Mods.SetEquals(
                new [] { "beta-sideways-hand" }), "ignored paused subset");
            Check(preview("pack-beta-animations\npack-beta-audio\n# complete\n").Mods.SetEquals(
                new [] { "beta-sideways-hand", "beta-radios-lite" }), "lost a simultaneous selection");
            Check(preview("pack-beta-audio\n# complete\n").Mods.SetEquals(
                new [] { "beta-radios-lite" }), "partial pack was expanded on restore");
            Check(initial.Mods.SetEquals(new [] { "beta-radios-lite" }) &&
                File.ReadAllText(ini) == saved, "preview mutated launch state");
            var choice = new HashSet<string> { "street", "shop" };
            Check(Collection.Resolve(edition, parts, choice).Count == 0 && choice.Count == 2,
                "dependent overlays must suspend without losing either choice");
            choice.Add("city");
            Check(Collection.Resolve(edition, parts, choice).Select(m => m.Id).SequenceEqual(
                new [] { "city", "street", "shop" }), "overlays did not return");
        }
    }
}
"""


CLAUDE_PROBE = r"""
#include "val/AppearanceModule.h"
#include "StockPlayerModel.h"
#include <fstream>
#include <set>
#include <vector>
int main(int argc, char** argv) {
    const std::string mode(argv[1]);
    CampaignAppearanceStart(std::filesystem::current_path());
    const auto* service = CampaignAppearanceApi();
    std::set<std::string> keys;
    Re3AppearanceChoice choice{sizeof(choice)};
    for (unsigned i=0; service->choice(nullptr,i,&choice); ++i) {
        if (!keys.insert(choice.key).second) return 1;
        if (std::string(choice.key) == "$$storyalex" &&
            (!choice.visible || !choice.selectable || std::string(choice.label)!="Claude (Alex)")) return 2;
    }
    if (keys.count("$$storyalex") != (mode != "other")) return 3;
    for (const char* key : {"$$storybeta", "$$storye3", "$$storyfulger", "$$storyround",
                             "$$storymafia", "$$storylate", "$$user-probe"})
        if (keys.count(key) != (mode == "story")) return 4;
    if (mode == "other") return 0;
    Re3AppearancePlan actor{sizeof(actor)};
    if (!service->plan(nullptr,nullptr,"$$storyalex",0,&actor) ||
        std::string(actor.texture)!="playa5" ||
        std::filesystem::path(actor.model.path).parent_path().filename()!="e3-player") return 5;
    if (mode == "story" && (!service->plan(nullptr,nullptr,"$$user-probe",1,&actor) ||
        std::filesystem::path(actor.model.path).filename() != "user-probe.dff")) return 6;
    for (const char* name : {"player","playerp","playerx","playerh"}) {
        auto file = std::filesystem::path(argv[2]) / (std::string(name)+".dff");
        std::ifstream input(file,std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)), {});
        gta2k_skin::Chunk clump{};
        if (bytes.empty() || gta2k_skin::FullPlayerClump(bytes.data(),uint32_t(bytes.size()),clump)
                != (std::string(name)!="playerh")) return 7;
    }
    return 0;
}
"""


class LiveProfileTest(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows native appearance catalogue")
    def test_claude_rigs_and_appearance_catalogue(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        repo = SOURCE.parents[1]
        content = Path(os.environ.get("OPEN_BETA_ROOT", repo / "build/game"))
        # Modern packages assemble some models from recipes on launch.
        # Inspect the resolved directory so the probe sees the full set.
        models = content / "collection-live/e3-player/real"
        if not models.is_dir():
            models = content / "modloader/GTA III Beta/Alex's Beta Claude/assets/real"
        with TemporaryDirectory() as temp:
            root = Path(temp)
            catalogue = root / "src/extras/collection-appearance"
            files = staged()
            for name, body in files.items():
                if name.startswith("extras/collection-appearance/"):
                    path = root / "src" / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_text(body, encoding="latin1")
            self.assertIn("BetaPlayer() && skin && !strcmp(skin,DEFAULT_SKIN_NAME)", files["extras/AppearanceHost.cpp"])
            actor = files["extras/CollectionBetaPlayer.inc"]
            self.assertIn('BetaClaudeBody(*body,preview)', actor)
            self.assertIn('BetaClaudeBody(*body, false)', actor)
            self.assertIn("player.SetPlayerSkin(saved.c_str())", actor)
            self.assertIn("BetaVerifyClaude()", files["core/CollectionModMenu.cpp"])
            (catalogue / "check.cpp").write_text(CLAUDE_PROBE, encoding="ascii")
            cmd = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /I"{repo / "src/engine/shared"}" '
                   f'/I"{repo / "src/engine/integration"}" check.cpp /TP val/AppearancePolicy.inc val/PreviewPolicy.inc')
            subprocess.run(cmd, check=True, cwd=catalogue, shell=True, creationflags=flags)
            for directory in ("e3-player", "e3-player/real", "story-claude"):
                path = root / "collection-live" / directory
                path.mkdir(parents=True)
                if directory == "story-claude":
                    (path / "skins.txt").write_text("user-probe\tCustom\tmodel\tjacket\n", encoding="ascii")
                else:
                    for suffix in ("dff", "txd"):
                        (path / f"player.{suffix}").touch()
            if not models.is_dir() and "OPEN_BETA_ROOT" not in os.environ:
                self.skipTest("Set OPEN_BETA_ROOT to a resolved profile or an extracted 1.0 package")
            for mode in ("demo", "story", "other"):
                env = dict(os.environ, GTA_COLLECTION_TABLE_outfits=str(SOURCE / "data/outfits.tsv"),
                           GTA_COLLECTION_STORY_SESSION=str(int(mode == "story")),
                           GTA_COLLECTION_DEMO_SESSION=str(int(mode == "demo")))
                subprocess.run([catalogue / "check.exe", mode, models], cwd=root, env=env,
                               check=True, timeout=10, creationflags=flags)

    @unittest.skipUnless(os.name == "nt", "integrated .NET Framework profile")
    def test_preview_and_mount_ownership(self):
        from tools.open_beta.build import build_profile_library
        csc = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
        with TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            binary = root / "runtime/re3"
            binary.mkdir(parents=True)
            build_profile_library(binary, integrated=True)
            tables = binary / "engine/profiles"
            tables.mkdir(parents=True, exist_ok=True)
            for name in ("launcher.tsv", "resources.tsv", "groups.tsv", "weapons.tsv", "scripts.tsv", "outfits.tsv", "loading.tsv"):
                (tables / name).write_bytes((SOURCE / "data" / name).read_bytes())
            probe = binary / "Probe.cs"
            probe.write_text(PROFILE_PROBE, encoding="ascii")
            exe = probe.with_suffix(".exe")
            subprocess.run([csc, "/nologo", "/warnaserror+", "/platform:x64",
                            f"/addmodule:{binary / 'Collection.netmodule'}", f"/out:{exe}", probe],
                           check=True, cwd=binary, creationflags=subprocess.CREATE_NO_WINDOW)
            inputs = []
            if os.environ.get("OPEN_BETA_ROOT"):
                content = Path(os.environ["OPEN_BETA_ROOT"]).resolve()
                defaults = SOURCE.parents[1] / "mods/open_beta/profiles/Beta.ini"
                if os.environ.get("OPEN_BETA_COMPLETE"):
                    from mods.open_beta.additions import preset
                    expanded = root / "complete.ini"
                    expanded.write_bytes(preset(defaults.read_bytes()))
                    inputs = [content, expanded, "54"]
                else:
                    inputs = [content, defaults, "36"]
            result = subprocess.run([exe, root, *inputs], timeout=45, cwd=binary, capture_output=True,
                                    text=True, creationflags=subprocess.CREATE_NO_WINDOW)
            self.assertEqual(result.returncode, 0, result.stderr)


class LiveEngineTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.files = staged()
        cls.menu = cls.files["core/CollectionModMenu.cpp"]

    def test_stream_wait_rechecks_worker_completion_even_after_a_stale_wake(self):
        stream = self.files["core/CdStream.cpp"].split("CdStreamSync(int32 channel)", 1)[1].split("\n}", 1)[0]
        self.assertIn("while (read->nSectorsToRead || read->bReading)", stream)
        self.assertIn("WaitForSingleObject(read->pDoneSemaphore, 2);", stream)
        self.assertLess(stream.index("read->bLocked = true;"), stream.index("while ("))
        self.assertGreater(stream.index("read->bLocked = false;"), stream.index("SwitchToThread();"))
        self.assertNotIn("INFINITE", stream)
        self.assertNotIn("bReading =", stream)
        self.assertIn("return read->nStatus;", stream)
        self.assertIn("DWORD NumberOfBytesTransferred;", stream)
        self.assertEqual(stream.count("read->bLocked = true;"), 1)

    def test_live_data_does_not_start_a_session_or_commit_verification(self):
        self.assertNotIn('#include "BetaVerification.inc"', self.files["core/main.cpp"])
        self.assertRegex(self.menu, r'(?s)#ifdef INTEGRATED_BETA\n#include "RncPlugin.h".*?BetaSimpleSwitch.*?#include "BetaLive.inc"')
        launcher = source("Collection.cs")
        self.assertLess(launcher.index("if (DirectBeta.Verify) return 0;"),
                        launcher.index("CollectionModProfile.Commit("))
        self.assertNotIn("IsAlternate", source("BetaMount.cs"))
        block = launcher.split("Func<string, string> refresh = id => {", 1)[1].split("};", 1)[0]
        self.assertNotIn("StartGame(", block)
        self.assertIn("DirectBeta.ResolveFiles(", block)
        self.assertIn("CollectionModProfile.LiveMembers(", block)
        callback = source("DirectBeta.cs")
        self.assertIn('HostExport("CollectionRegisterLive"', callback)
        self.assertIn("register(null)", callback)
        self.assertNotIn("Process.Start(", callback)
        self.assertNotIn("ComposeLive(", callback)

    @unittest.skipUnless(os.name == "nt", "Windows integrated player")
    def test_feature_snapshot_tracks_activation_rollback_and_pending_session(self):
        live = self.files["core/BetaLive.inc"]
        updates = re.findall(r'_putenv_s\(key,[^\n]+\n\s*InvalidateProfile\(\);', live)
        self.assertEqual(len(updates), 4)
        self.assertIn("FreeEnvironmentStringsA(block);\n    CollectionFeatures::InvalidateProfile();",
                      self.files["skel/win/win.cpp"])
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        with TemporaryDirectory() as temp:
            root = Path(temp)
            for header in ("CollectionFeatures.h", "RncPlugin.h", "TitleFeatures.h", "ModText.h", "ModData.h", "WeaponBindings.h"):
                (root / header).write_text(self.files["core/" + header], encoding="latin1")
            (root / "E3LogoFade.h").write_text(self.files["renderer/E3LogoFade.h"], encoding="latin1")
            (root / "publish.cpp").write_text(r'''
#include "CollectionFeatures.h"
void publish() { CollectionFeatures::InvalidateProfile(); }
''')
            (root / "check.cpp").write_text(r'''
#include "CollectionFeatures.h"
#include "E3LogoFade.h"
#include <cassert>
void publish();
bool pending = false;
bool BetaSessionDemo(bool wanted) { return pending ? false : wanted; }
int main() {
    using namespace CollectionFeatures;
    E3LogoFade logo;
    const E3LogoFade::Timing timing{120,100,250};
    assert(logo.update(true, 16, timing) == 0); // Pager already on screen at load.
    assert(logo.update(false, 120, timing) == 0);
    assert(logo.update(false, 125, timing) == 128);
    assert(logo.update(false, 125, timing) == 255);
    assert(logo.update(true, 50, timing) == 128 && logo.update(true, 0, timing) == 128);
    assert(logo.update(true, 50, timing) == 0);
    assert(logo.update(false, 100, timing) == 0 && logo.update(true, 10, timing) == 0);
    for (int i = 0; i < 37; ++i) logo.update(false, 10, timing);
    assert(logo.update(false, 0, timing) == 255);
    _putenv_s("GTA_COLLECTION_COMPONENTS","0");
    _putenv_s("GTA_COLLECTION_DEMO_SESSION","0");
    assert(!Component("prefix",true) && !IiiBeta());
    _putenv_s("GTA_COLLECTION_COMPONENTS","1");
    _putenv_s("GTA_COLLECTION_ACTIVE","|prefix-more|");
    _putenv_s("GTA_COLLECTION_DEMO_SESSION","1");
    publish();
    pending = true;
    assert(!Component("prefix",true) && Component("prefix-more",false) && !IiiBeta());
    pending = false;
    assert(IiiBeta() && !IiiDemo());
    _putenv_s("GTA_COLLECTION_ACTIVE","|e3-startup|beta-vehicle-lighting|");
    publish();
    assert(IiiDemo() && StartInGame() && BetaVehicleLighting());
    assert(Component("e3-startup",false) && !Component("startup",true));
    _putenv_s("GTA_COLLECTION_ACTIVE","||");
    publish();
    assert(!Component("e3-startup",true) && !BetaVehicleLighting() && !IiiDemo());
    _putenv_s("GTA_COLLECTION_ACTIVE","|prefix-more|");
    publish();
    assert(!IiiDemo() && !BetaVehicleLighting() && Component("prefix-more",false));
    _putenv_s("GTA_COLLECTION_ACTIVE","");
    _putenv_s("GTA_COLLECTION_DEMO_SESSION","0");
    publish();
    assert(!Component("prefix-more",true) && !IiiBeta());
    _putenv_s("GTA_COLLECTION_ACTIVE","|e3-player|");
    _putenv_s("GTA_COLLECTION_DELIVERY","1");
    publish();
    assert(StartInGame() && !IiiDemo() && !IiiBeta() && BetaPlayer());
    _putenv_s("GTA_COLLECTION_DELIVERY","0");
    publish();
    assert(!StartInGame() && !IiiDemo() && BetaPlayer());
}
''')
            cmd = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /MT /DINTEGRATED_BETA '
                   'check.cpp publish.cpp /Fe:probe.exe')
            subprocess.run(cmd, check=True, cwd=root, shell=True, creationflags=flags)
            subprocess.run([root / "probe.exe"], check=True, cwd=root, timeout=15, creationflags=flags,
                           env=dict(os.environ, GTA_COLLECTION_TABLE_features=str(SOURCE / "data/features.tsv")))

    def test_refreshes_component_consumers_and_streams(self):
        features = self.files["core/CollectionFeatures.h"]
        self.assertNotIn("static const char* active =", features)
        self.assertIn("GTA_COLLECTION_LINKED_PROFILE", features)
        self.assertIn("BetaVerifyRegularMods()", self.files["control/BetaLiveScript.inc"])
        for name in ("audio/BetaLiveAudio.inc", "animation/BetaLiveAnimation.inc", "audio/CollectionSoundBanks.inc"):
            policy = {"BetaLiveAudio.inc":"LiveRadio", "BetaLiveAnimation.inc":"LiveAnimation",
                      "CollectionSoundBanks.inc":"SoundBanks"}[Path(name).name]
            self.assertIn(f'CollectionFeatures::SessionPolicy("{policy}")', self.files[name])
        wheels = self.files["core/BetaLiveStreams.inc"]
        self.assertIn("vehicles && !refreshWheels(root)", wheels)
        self.assertIn("rim && tread", wheels)
        for getter in ("StoryDarkel", "BedfordAvenue", "KeepPlayerOutfit", "BetaVehicleLighting",
                       "IiiBeta"):
            body = features.split(f"inline bool {getter}()", 1)[1].split("}", 1)[0]
            self.assertNotIn("static const bool enabled", body, getter)
        for file in ("renderer/Coronas.cpp", "renderer/Hud.cpp", "extras/GirlsHost.cpp", "extras/EnvironmentHost.cpp"):
            self.assertNotIn("static const bool flag", self.files[file])
        self.assertIn("BetaStream::find(model,texture)", self.menu)
        self.assertIn("BetaReleaseUnused();", self.files["core/Streaming.cpp"])
        self.assertIn("BetaLivePlacementShutdown();", self.files["core/World.cpp"])
        self.assertIn("BetaMap::remember(entity, line);", self.files["core/FileLoader.cpp"])
        stream = self.files["core/BetaLiveStreams.inc"]
        self.assertIn("current.swap(next)", stream)
        self.assertIn("delayed.insert(", stream)
        self.assertIn("CStreaming::FlushChannels()", stream)

    def test_real_sound_and_animation_consumers(self):
        live = self.files["core/BetaLive.inc"]
        self.assertIn("BetaLiveAudio(id,enabled,path)", live)
        self.assertIn("BetaLiveAnimation(path,enabled)", live)
        self.assertIn("BetaAudio::Selected(nFile)", self.files["audio/sampman_oal.cpp"])
        banks = self.files["audio/CollectionSoundBanks.inc"]
        self.assertIn('ModData::MenuOwner(beta ? "sounds" : "world-sounds")', banks)
        self.assertIn("operation\tsounds\tpack-beta-sounds", source("data/groups.tsv"))
        self.assertIn("if (enabled && !beta)", banks)
        self.assertLess(banks.index("CollectionReadSamples(table.get()"), banks.index("channel.Stop()"))
        audio = self.files["audio/BetaLiveAudio.inc"]
        self.assertIn('ModData::Rows("missions")', audio)
        streams = source("data/missions.tsv")
        self.assertEqual(set(re.findall(r"^stream\t\w+\t(\w+\.(?:wav|mp3))\t", streams, re.M)),
                         {"head.wav", "lips.wav", "police.wav", "a3_ss.wav", "c1_tex.mp3"})
        self.assertIn("OpenStreamedSound(&probe, index)", audio)
        self.assertIn("GetSampleBaseFrequency(i)", audio)
        self.assertIn("memcmp(block.data(), pcm", audio)
        self.assertIn("BetaLiveAssociation(*assoc)", self.files["animation/RpAnimBlend.cpp"])
        manager = self.files["animation/AnimManager.cpp"]
        self.assertLess(manager.index("BetaAnimation::Unloading()"), manager.index("ms_animCache.Shutdown()"))
        self.assertIn("BetaAnimation::Loaded()", manager)
        animation = self.files["animation/BetaLiveAnimation.inc"]
        self.assertIn("wrist->GetKeyFrame(i)->rotation", animation)
        self.assertIn("run->hierarchy != cycle", animation)
        self.assertNotIn("CAnimManager::Shutdown(", animation)

    def test_reward_sights_use_the_base_class_but_icons_keep_weapon_identity(self):
        hud = self.files["renderer/Hud.cpp"]
        self.assertIn("sightType = Re3AlphaWeaponIconBase(WeaponType)", hud)
        self.assertIn("sightType >= WEAPONTYPE_COLT45 && sightType <= WEAPONTYPE_M16", hud)
        self.assertIn("sightType == WEAPONTYPE_M16", hud)
        self.assertIn("WeaponType, betaWeaponHud, betaHudColours", hud)
        drawing = self.files["renderer/CollectionBetaHud.inc"]
        self.assertIn("WeaponBindings::Icon(weapon)", drawing)
        self.assertIn("art != weaponArt", drawing)
        self.assertIn("renderReward(projection, weapon, *view)", drawing)
        art = self.files["renderer/BetaRewardIcons.h"]
        self.assertIn("model->GetRwObject()", art)
        self.assertIn("art.triangle(", art)

    def test_minigun_does_not_share_the_m16_effect_counter(self):
        fire = self.files["weapons/Weapon.cpp"].split("CWeapon::FireInstantHit(", 1)[1]
        shot = fire.split("case WEAPONTYPE_MINIGUN:", 1)[1].split("case WEAPONTYPE_M16:", 1)[0]
        self.assertIn("Re3MinigunShot(*this, *shooter, *fireSource);", shot)
        self.assertIn("break;", shot)
        effects = self.files["extras/AlphaWeaponHost.cpp"].split("void Re3MinigunShot(", 1)[1].split("\n}", 1)[0]
        self.assertIn("HeldWeaponTransform(", effects)
        self.assertEqual(effects.count("weapon.AddGunshell("), 1)
        self.assertIn("PARTICLE_GUNFLASH_NOANIM, muzzle", effects)

    def test_story_rewards_use_their_own_fire_and_reload_animations(self):
        host = self.files["extras/AnimationHost.cpp"]
        table = source("data/weapons.tsv").splitlines()
        self.assertIn("asset\trewardBank\tmodels/betadk.ifp", table)
        self.assertIn('WeaponBindings::Asset("rewardBank")', host)
        self.assertIn('CollectionFeatures::SessionPolicy("WeaponPoseLayer") || CollectionFeatures::WeaponEffects()', host)
        names = [row.split("\t")[1] for row in table if row.startswith("clip\t") and row.endswith("\t1")]
        self.assertEqual(names, ["vc_python_fire", "vc_python_cfire", "vc_python_reload", "vc_minigun_fire"])
        self.assertNotIn("vc_python", self.files["animation/BetaLiveAnimation.inc"])
        info = self.files["weapons/WeaponInfo.cpp"].split("if (Gta2kHasWeaponPoseAnimations())", 1)[1]
        self.assertIn("WeaponBindings::Get().poses", info)
        self.assertIn("~WEAPONFLAG_CANAIM_WITHARM", info)
        self.assertIn("pose 27 0 1 10 31 14 16 1".replace(" ", "\t"), table)
        self.assertIn("pose 30 3 -1 11 13 11 0 0".replace(" ", "\t"), table)
        self.assertIn("ANIM_STD_PYTHON_FIRE ? ANIM_STD_PYTHON_RELOAD", self.files["extras/AlphaWeaponHost.cpp"])
        fight = self.files["peds/PedFight.cpp"]
        self.assertIn("GetAssociation(GetClump(), ANIM_STD_PYTHON_RELOAD)", fight)
        attack = fight.split("CPed::Attack(void)", 1)[1]
        self.assertLess(attack.index("reloadAnim = Re3ViceCityGunReload(ourWeapon->m_AnimToPlay)"),
                        attack.index("BlendAnimation(GetClump(), ASSOCGRP_STD, reloadAnim,"))
        self.assertIn("Re3ViceCityGunReload(weaponInfo->m_AnimToPlay)", self.files["peds/PlayerPed.cpp"])

    def test_new_game_drops_garage_references_from_the_previous_world(self):
        garages = self.files["control/Garages.cpp"]
        reset = garages[:garages.index("NumGarages = 0;")]
        self.assertIn("for (auto &garage : aGarages)", reset)
        self.assertIn("garage.m_eGarageType = GARAGE_NONE;", reset)
        self.assertIn("garage.m_pDoor1 = garage.m_pDoor2 = nil;", reset)
        self.assertIn("garage.m_pTarget = nil;", reset)
        self.assertIn(">= CGarages::NumGarages || !garage.IsUsed()", self.files["core/main.cpp"])

    def test_incompatible_script_requires_new_game_and_real_vm_readback(self):
        script = self.files["control/BetaLiveScript.inc"]
        self.assertIn("return ::BetaSessionDemo(enabled);", self.files["core/CollectionFeatures.h"])
        pending = script.split("!Compatible(data)", 1)[1].split("return true;", 1)[0]
        self.assertIn("pending.swap(data)", pending)
        self.assertNotIn("memcpy(", pending)
        self.assertIn("BetaLiveBeginGame();", self.files["core/Game.cpp"])
        vm = self.files["control/Script.cpp"]
        self.assertLess(vm.index("ReadMultiScriptFileOffsetsFromScript();"), vm.index("BetaLiveScriptStarted();"))
        for path in ("control/Script6.cpp", "control/ScriptDebug.cpp"):
            self.assertIn("if (!BetaLiveMissionBytes(offset,", self.files[path])
        self.assertIn("BetaLiveTranslation(key,", self.files["text/Text.cpp"])
        self.assertIn("memcmp(CTheScripts::ScriptSpace+code", script)
        self.assertIn("generation != betaScriptGeneration && BetaLiveScriptReady()", script)
        self.assertNotIn("core/BetaVerification.inc", self.files)
        self.assertNotIn("core/VerifySlots.inc", self.files)
        self.assertIn("BetaLiveCapture(file.c_str())", self.menu)
        menu = re.sub(r"\s+", "", self.menu)
        self.assertIn('if(mod.id!=ModData::MenuOwner("mode")||!BetaLiveScriptPending())mod.applied=mod.enabled;', menu)
        self.assertIn('ModData::Caption("pending")', self.menu)
        self.assertIn("caption\tpending\tApplies on New Game", source("data/groups.tsv"))
        self.assertIn("!BetaLiveScriptReady())returnfalse;entry.applied=entry.enabled;", menu)
        self.assertIn("NEW_GAME", self.menu)

    def test_smoke_checks_both_directions_and_fails_unobserved_items(self):
        smoke = self.menu.split("bool CollectionVerifyLiveSwitches(bool frontend)", 1)[1].split(
            "int CollectionModMenu::ListIndex", 1)[0]
        compact = re.sub(r"\s+", "", smoke)
        self.assertIn("BetaLive::transactions==prior+1", compact)
        self.assertIn("BetaLive::transactions==prior+2", compact)
        self.assertIn("!BetaLiveScriptPending()&&observed()", compact)
        self.assertIn("FAIL unobserved switch", smoke)
        self.assertNotIn("requiresRestart", self.files["core/BetaLive.inc"] + smoke)
        self.assertNotIn("pending_restart=", smoke)
        self.assertIn("exercised.size()!=mods.size()", compact)
        self.assertIn("BetaLive::modelChangeMatches(entry.id,entry.enabled)", compact)
        self.assertIn("!BetaLive::apply(mod.id,true)", self.menu)
        self.assertIn("BetaLive::cityMatches(entry.enabled)", smoke)
        self.assertIn("BetaLiveAudioMatches(", smoke)
        self.assertIn("BetaLiveAnimationMatches(", smoke)
        self.assertLess(smoke.index("BetaVerifyClaude()"), smoke.index('flag(CollectionFeatures::FeatureOwner("BetaPlayer")'))
        windows = self.files["skel/win/win.cpp"]
        self.assertEqual(windows.count("CollectionFeatures::StartInGame()"), 4)
        self.assertNotIn("CollectionFeatures::IiiDemo()", windows)
