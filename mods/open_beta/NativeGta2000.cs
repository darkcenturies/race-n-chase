using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace GtaCollection
{
    static class NativeGta2000
    {
        internal const string ProfileMarker = "# gta2000-native";
        internal const string Campaign = "masks-campaign";
        internal const string Settings = "gta-2k.ini";
        internal const string Story = "g2k-story";

        internal static bool IsEdition(Edition edition) { return edition.DefaultMod == Campaign; }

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
            pending.ExceptWith(mods.Where(mod => mod.Scope == "GTA 2000" && IsContent(mod)).Select(mod => mod.Id));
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
            string liveText = Path.Combine(scratch, "collection-live", "world-language");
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
            File.WriteAllText(Path.Combine(scratch, "modloader", "required.vals"), "gta2k-campaign\n");
            string path = Path.Combine(scratch, "modloader", campaign.NativeFolder, "assets.mounts");
            if (!File.Exists(path)) return;
            // The foundation owns permanent files at the native paths the engine reads.
            var lines = File.ReadAllLines(path);
            var retained = lines.Where(line => {
                string[] fields = line.Split('\t');
                if (fields.Length != 2 || File.Exists(Path.Combine(scratch, fields[1]))) return true;
                if (ReleaseData.HasWorldParts(Collection.Root) &&
                    ((!enabled.Any(m=>m.Id=="world-controls") && fields[0].EndsWith("btns.txd",StringComparison.OrdinalIgnoreCase)) ||
                     (!enabled.Any(m=>m.Id=="world-sounds") && fields[0].StartsWith("audio/LibertyEx.",StringComparison.OrdinalIgnoreCase)))) return false;
                string target = fields[1].Replace('\\', '/');
                if (target.Equals("modloader/valkyrie-resources/models/radio.txd", StringComparison.OrdinalIgnoreCase) ||
                    File.Exists(Path.Combine(scratch, fields[0]))) return false;
                throw new FileNotFoundException("Missing campaign resource for " + fields[0], fields[1]);
            }).ToArray();
            if (retained.Length != lines.Length) File.WriteAllLines(path, retained);
            string dat = Path.Combine(Path.GetDirectoryName(path), "world", "data", "gta3.dat");
            if (File.Exists(dat) && (Directory.Exists(Path.Combine(scratch,"collection-live","g2k-radar")) ||
                !File.Exists(Path.Combine(scratch, "modloader", campaign.NativeFolder, "world", "models", "core-radar.img"))))
            {
                var encoding = System.Text.Encoding.GetEncoding(28591);
                const string radar = "CDIMAGE modloader/valkyrie-base/world/models/core-radar.img";
                File.WriteAllLines(dat, File.ReadAllLines(dat, encoding).Where(line =>
                    !line.Trim().Equals(radar, StringComparison.OrdinalIgnoreCase)), encoding);
            }
            const string propsId = "restoredguy-restored-mapping";
            string ownershipFile = Path.Combine(scratch,"collection-appearance.txt");
            var owned = File.Exists(ownershipFile) ? File.ReadAllLines(ownershipFile)
                .Select(line => line.Split('\t')).Where(row => row.Length == 3 && row[0] == propsId)
                .Select(row => row[2]).ToArray() : new string[0];
            const string mapFolder = "modloader/restoredguy-restored-mapping/world/portland2019/data/maps/";
            var propFiles = new[] {"07_props.ipl","08_trees.ipl"};
            if (File.Exists(dat) && propFiles.All(f => owned.Contains((mapFolder+f).Replace('/','\\'),StringComparer.OrdinalIgnoreCase)))
            {
                string staged = Path.Combine(scratch,"collection-live",propsId);
                Directory.CreateDirectory(staged);
                File.WriteAllText(Path.Combine(staged,"placements"),"");
            }
            else if (File.Exists(dat) && !enabled.Any(mod => mod.NativeFolder == propsId))
            {
                const string props = "IPL modloader/restoredguy-restored-mapping/world/portland2019/data/maps/";
                var encoding = System.Text.Encoding.GetEncoding(28591);
                File.WriteAllLines(dat, File.ReadAllLines(dat, encoding).Where(line =>
                    !line.Trim().Equals(props + "07_props.ipl", StringComparison.OrdinalIgnoreCase) &&
                    !line.Trim().Equals(props + "08_trees.ipl", StringComparison.OrdinalIgnoreCase)), encoding);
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
