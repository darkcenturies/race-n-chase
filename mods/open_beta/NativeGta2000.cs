using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace GtaCollection
{
    static class NativeGta2000
    {
        internal const string ProfileMarker = "# gta2000-native";
        static readonly string[][] Rules = Collection.ModTable("resources").ToArray();
        static readonly string[][] Operations = Collection.ModTable("groups")
            .Where(r => r.Length == 3 && r[0] == "operation" && Collection.ValidId(r[2])).ToArray();
        internal static string Owner(string action)
        {
            return Operations.Where(r => r[1] == action).Select(r => r[2]).FirstOrDefault() ?? "";
        }
        internal static bool IsEdition(Edition edition) { return edition != null && edition.Role == "mounted-world"; }
        internal static string Campaign { get {
            var owner = Collection.Editions.SingleOrDefault(IsEdition);
            return owner == null ? "" : owner.DefaultMod;
        } }
        internal static string Story { get { return Owner("world-story"); } }
        static string[] Contract()
        {
            var row = Rules.SingleOrDefault(r => r.Length == 3 && r[0] == "mounted-world" &&
                Collection.ValidId(r[1]) && Collection.ValidId(r[2]));
            if (row == null) throw new InvalidDataException("Missing mounted world configuration.");
            return row;
        }
        internal static string Settings { get { return Contract()[1] + ".ini"; } }
        internal static bool AllowsFolder(string scope, string id, string folder, bool loose, string[] engines)
        {
            return id == folder && Rules.Any(r => r.Length == 5 && r[0] == "native-folder" &&
                r[1] == scope && r[2] == id && (r[3] == "any" || (r[3] == "packed" && !loose)) &&
                (r[4] == "*" || engines.SequenceEqual(new[] { r[4] })));
        }
        internal static bool Gated(string family)
        {
            return Rules.Any(r => r.Length == 2 && r[0] == "foundation-gated" && r[1] == family);
        }
        internal static string AssetKey(string family, string relative)
        {
            if (Rules.Any(r => r.Length == 3 && r[0] == "native-texture" && r[1] == family &&
                String.Equals(relative, r[2], StringComparison.OrdinalIgnoreCase)))
                return Path.ChangeExtension(relative, ".rwtexture");
            if (Rules.Any(r => r.Length == 2 && r[0] == "native-models" && r[1] == family))
            {
                string ext = Path.GetExtension(relative);
                if (String.Equals(ext, ".dff", StringComparison.OrdinalIgnoreCase)) return Path.ChangeExtension(relative, ".rwmodel");
                if (String.Equals(ext, ".txd", StringComparison.OrdinalIgnoreCase)) return Path.ChangeExtension(relative, ".rwtexture");
            }
            return relative;
        }

        internal sealed class PlacementSet
        {
            internal string Provider, Ide;
            internal string[] Scenes;
        }

        internal static PlacementSet Placements()
        {
            var row = Collection.ModTable("world").FirstOrDefault(r => r.Length >= 5 && r[0] == "props");
            if (row == null) return null;
            for (int i = 1; i < row.Length; ++i)
            {
                string part = row[i];
                if (part.Length == 0 || part.StartsWith("/") || part.EndsWith("/") || part.Contains("..") ||
                    part.Any(c => !"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-./".Contains(c)) ||
                    (i != 2 && part.Contains("/")) || (i <= 2 && part.Contains(".")) ||
                    (i >= 3 && Path.GetExtension(part) != (i == 3 ? ".ide" : ".ipl")))
                    throw new InvalidDataException("Invalid placement path in the world table.");
            }
            string root = "modloader/" + row[1] + "/" + row[2] + "/";
            return new PlacementSet { Provider = row[1], Ide = root + row[3],
                Scenes = row.Skip(4).Select(name => root + "maps/" + name).ToArray() };
        }

        internal static bool IsContent(Mod mod) { return mod.NativeFolder.Length != 0; }

        internal static void AddDefaults(HashSet<string> enabled, List<Mod> available)
        {
            if (enabled.Contains(Campaign))
                enabled.UnionWith(available.Where(mod => IsContent(mod) && mod.DefaultEnabled).Select(mod => mod.Id));
        }

        internal static void SuspendIncompleteCampaign(List<Mod> mods, HashSet<string> pending)
        {
            var campaign = mods.FirstOrDefault(mod => mod.Id == Campaign && IsContent(mod));
            if (campaign == null || !pending.Contains(Campaign) || campaign.Dependencies.All(pending.Contains))
                return;
            pending.ExceptWith(mods.Where(mod => mod.Scope == campaign.Scope && IsContent(mod)).Select(mod => mod.Id));
        }

        internal static void SelectRetailStory(string baseline, Mod campaign, IDictionary<string, string> files)
        {
            foreach (string asset in new[] { @"data\main.scm", @"anim\cuts.img", @"anim\cuts.dir" })
            {
                string original = Path.Combine(baseline, asset);
                if (!File.Exists(original))
                    throw new FileNotFoundException("Missing imported GTA III story asset", original);
                files[asset] = original;
            }
            // The VM and the campaign's resource resolver can both open main.scm.
            files[Path.Combine("modloader", campaign.NativeFolder, @"world\data\main.scm")] = files[@"data\main.scm"];
        }

        internal static void StageRetailStoryText(string scratch, string baseline)
        {
            string originalText = Path.Combine(baseline, "text");
            string english = Path.Combine(originalText, "american.gxt");
            if (!File.Exists(english))
                throw new FileNotFoundException("Missing imported GTA III story text", english);
            string baseText = Path.Combine(scratch, "text");
            string language = Owner("world-language");
            string liveText = language.Length == 0 ? null : Path.Combine(scratch, "collection-live", language);
            foreach (string folder in new[] { baseText, liveText }.Where(Directory.Exists))
                foreach (string file in Directory.GetFiles(folder, "*.gxt"))
                {
                    string name = Path.GetFileName(file);
                    if (name.StartsWith("on-", StringComparison.OrdinalIgnoreCase)) name = name.Substring(3);
                    if (name.StartsWith("off-", StringComparison.OrdinalIgnoreCase)) name = name.Substring(4);
                    string original = Path.Combine(originalText, name);
                    if (name.Equals("english.gxt", StringComparison.OrdinalIgnoreCase) || !File.Exists(original))
                        original = english;
                    string temporary = file + ".story-tmp";
                    FrontendText.MergeRetailStory(original, file, temporary);
                    // The staged path can be a hard link to imported data.
                    File.Delete(file);
                    File.Move(temporary, file);
                }
        }

        internal static void StageMounts(string scratch, Mod campaign, List<Mod> enabled)
        {
            File.WriteAllText(Path.Combine(scratch, "modloader", "required.vals"), Contract()[2] + "\n");
            string path = Path.Combine(scratch, "modloader", campaign.NativeFolder, "assets.mounts");
            if (!File.Exists(path)) return;
            // The foundation owns permanent files at the native paths the engine reads.
            var lines = File.ReadAllLines(path);
            var retained = lines.Where(line => {
                string[] fields = line.Split('\t');
                if (fields.Length != 2 || File.Exists(Path.Combine(scratch, fields[1]))) return true;
                if (ReleaseData.HasWorldParts(Collection.Root) &&
                    ((!enabled.Any(m=>m.Id==Owner("world-controls")) && fields[0].EndsWith("btns.txd",StringComparison.OrdinalIgnoreCase)) ||
                     (!enabled.Any(m=>m.Id==Owner("world-sounds")) && fields[0].StartsWith("audio/LibertyEx.",StringComparison.OrdinalIgnoreCase)))) return false;
                string target = fields[1].Replace('\\', '/');
                if (target.Equals("modloader/" + Owner("resource-provider") + "/models/radio.txd", StringComparison.OrdinalIgnoreCase) ||
                    File.Exists(Path.Combine(scratch, fields[0]))) return false;
                throw new FileNotFoundException("Missing campaign resource for " + fields[0], fields[1]);
            }).ToArray();
            if (retained.Length != lines.Length) File.WriteAllLines(path, retained);
            string dat = Path.Combine(Path.GetDirectoryName(path), "world", "data", "gta3.dat");
            var mapBank = Owner("map-bank");
            if (File.Exists(dat) && ((mapBank.Length > 0 && Directory.Exists(Path.Combine(scratch,"collection-live",mapBank))) ||
                !File.Exists(Path.Combine(scratch, "modloader", campaign.NativeFolder, "world", "models", "core-radar.img"))))
            {
                var encoding = System.Text.Encoding.GetEncoding(28591);
                string radar = "CDIMAGE modloader/" + campaign.NativeFolder + "/world/models/core-radar.img";
                File.WriteAllLines(dat, File.ReadAllLines(dat, encoding).Where(line =>
                    !line.Trim().Equals(radar, StringComparison.OrdinalIgnoreCase)), encoding);
            }
            var placements = Placements();
            if (placements == null) return;
            string propsId = placements.Provider;
            string ownershipFile = Path.Combine(scratch,"collection-appearance.txt");
            var owned = File.Exists(ownershipFile) ? File.ReadAllLines(ownershipFile)
                .Select(line => line.Split('\t')).Where(row => row.Length == 3 && row[0] == propsId)
                .Select(row => row[2]).ToArray() : new string[0];
            if (File.Exists(dat) && placements.Scenes.All(f => owned.Contains(f.Replace('/','\\'),StringComparer.OrdinalIgnoreCase)))
            {
                string staged = Path.Combine(scratch,"collection-live",propsId);
                Directory.CreateDirectory(staged);
                File.WriteAllText(Path.Combine(staged,"placements"),"");
            }
            else if (File.Exists(dat) && !enabled.Any(mod => mod.NativeFolder == propsId))
            {
                var directives = placements.Scenes.Select(f => "IPL " + f);
                var encoding = System.Text.Encoding.GetEncoding(28591);
                File.WriteAllLines(dat, File.ReadAllLines(dat, encoding).Where(line =>
                    !directives.Contains(line.Trim(), StringComparer.OrdinalIgnoreCase)), encoding);
            }
        }

        internal static void SaveDirectory(string userfiles, bool stockMenu = false)
        {
            if (stockMenu) Directory.CreateDirectory(userfiles);
            if (!Directory.Exists(userfiles)) return;
            var oldSlots = Directory.EnumerateFiles(userfiles, "GTA3sf*.b").ToArray();
            string profiles = Path.Combine(userfiles, "gta3d-campaign", "profiles");
            if (oldSlots.Length == 0 && (!stockMenu || (Directory.Exists(profiles) && Directory.EnumerateDirectories(profiles, "p-*").Any()))) return;
            string claude = Path.Combine(profiles, "p-636c61756465");
            Directory.CreateDirectory(claude);
            string metadata = Path.Combine(claude, "profile.txt");
            if (!File.Exists(metadata)) File.WriteAllText(metadata, "Claude\n");
            string active = Path.Combine(profiles, "active.txt");
            if (!File.Exists(active)) File.WriteAllText(active, Path.GetFileName(claude));
            foreach (string slot in oldSlots)
            {
                string target = Path.Combine(claude, Path.GetFileName(slot));
                if (File.Exists(target)) continue;
                string sidecar = slot + ".darkel";
                if (File.Exists(sidecar) && !File.Exists(target + ".darkel"))
                    File.Move(sidecar, target + ".darkel");
                File.Move(slot, target);
            }
        }

        internal static void StageSettings(string scratch, Mod campaign, string savedSettings, bool pixel,
                                           string[] graphics, bool deformation)
        {
            string defaults = Path.Combine(Path.GetDirectoryName(campaign.AssetRoot), Settings);
            string settings = File.Exists(savedSettings) ? savedSettings : defaults;
            string destination = Path.Combine(scratch, Settings);
            var contents = File.ReadAllLines(settings).ToList();
            SetOption(contents, "[Graphics]", "PixelGFX", pixel);
            SetOption(contents, "[Experimental]", "VehicleDeformation", deformation);
            if (pixel && graphics != null) contents = PixelGfx.ApplySection(contents, graphics);
            File.WriteAllLines(destination, contents);
        }

        static void SetOption(List<string> lines, string header, string key, bool enabled)
        {
            int section = lines.FindIndex(row => row.Trim().Equals(header, StringComparison.OrdinalIgnoreCase));
            if (section < 0)
            {
                lines.Add(header);
                section = lines.Count - 1;
            }
            int position = section + 1;
            while (position < lines.Count && !lines[position].TrimStart().StartsWith("[", StringComparison.Ordinal))
            {
                if (lines[position].Split('=')[0].Trim().Equals(key, StringComparison.OrdinalIgnoreCase))
                    lines.RemoveAt(position);
                else position++;
            }
            lines.Insert(section + 1, key + "=" + (enabled ? "1" : "0"));
        }
    }
}
