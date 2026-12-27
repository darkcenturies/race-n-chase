// Standalone Classic and named mod sets share the catalog but never share choices.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace GtaCollection
{
    static class ModPresets
    {
        static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        static string Ini { get { return RaceControl.PathBeside(AppDomain.CurrentDomain.BaseDirectory); } }
        static string Header { get { return RaceControl.Preset == null ? "[Mods]" : RaceControl.Header(RaceControl.Preset); } }

        static int Start(List<string> lines)
        {
            int header = lines.FindIndex(l => Names.Equals(l.Trim(), Header));
            if (header < 0 && RaceControl.Preset != null)
                throw new InvalidDataException("Missing " + Header + " in " + RaceControl.FileName);
            if (header >= 0 && lines.Skip(header + 1).Any(l => Names.Equals(l.Trim(), Header)))
                throw new InvalidDataException("Duplicate " + Header + " in " + RaceControl.FileName);
            return header;
        }

        static IEnumerable<int> Rows(List<string> lines, int header)
        {
            for (int i = header + 1; i < lines.Count; ++i)
            {
                string line = lines[i].Trim();
                if (line.StartsWith("[")) break;
                if (line.Length > 0 && !line.StartsWith(";") && !line.StartsWith("#")) yield return i;
            }
        }

        // IDs stay stable for bundled components. User folders keep their readable
        // names unless a name could be interpreted as INI syntax or another ID.
        static Dictionary<string, Mod> Keys(List<Mod> mods)
        {
            var keys = mods.ToDictionary(m => m.Id, Names);
            foreach (Mod mod in mods.Where(m => m.RootFolder))
            {
                string folder = Path.GetFileName(mod.AssetRoot);
                if (folder.Length > 0 && !keys.ContainsKey(folder) && folder.IndexOf('=') < 0 &&
                    "[;#".IndexOf(folder[0]) < 0 && folder == folder.Trim()) keys.Add(folder, mod);
            }
            return keys;
        }

        static string Key(string row)
        {
            int split = row.IndexOf('=');
            if (split <= 0) throw new InvalidDataException("Expected Mod=priority in " + Header + " for " + row);
            return row.Substring(0, split).Trim();
        }

        internal static LaunchProfile Read(Edition edition, List<Mod> mods)
        {
            var lines = File.ReadAllLines(Ini).ToList();
            int header = Start(lines);
            if (header < 0)
            {
                // A missing Classic section is an upgrade. Only import the old
                // selection once. An explicitly empty section always stays empty.
                string previous = BetaAssets.CheckedPath(Collection.Root, "profiles/Clean re3/enabled-mods.txt");
                var original = Collection.ParseProfile(File.Exists(previous) ? File.ReadAllLines(previous) : new string[0], edition);
                Save(mods, original, null);
                return original;
            }
            var keys = Keys(mods);
            var seen = new HashSet<Mod>();
            var selected = new LaunchProfile(new HashSet<string>());
            foreach (Mod mod in mods) mod.Priority = ModPriorities.Default;
            foreach (int i in Rows(lines, header))
            {
                string key = Key(lines[i]);
                string value = lines[i].Substring(lines[i].IndexOf('=') + 1).Trim();
                bool off = value.StartsWith("off,", StringComparison.OrdinalIgnoreCase);
                if (off) value = value.Substring(4);
                int priority;
                if (!Int32.TryParse(value, out priority) || priority < 0 || priority > 100)
                    throw new InvalidDataException("Use priority 0-100 for " + key + " in " + Header);
                Mod mod;
                // Keep absent loose folders in the INI so reinstalling restores their choices.
                if (!keys.TryGetValue(key, out mod)) continue;
                if (!seen.Add(mod)) throw new InvalidDataException("Duplicate mod " + key + " in " + Header);
                mod.Priority = priority;
                if (!off && priority > 0) selected.Mods.Add(mod.Id);
            }
            return selected;
        }

        internal static bool ConfirmSaves(string folder, IEnumerable<Mod> enabled, Func<string,bool> confirm)
        {
            // Offline installation cannot start a game or load a save.
            if (Environment.GetCommandLineArgs().LastOrDefault() == "--prepare-only") return true;
            if (!Enumerable.Range(1, 8).Any(slot => File.Exists(Path.Combine(folder, "GTA3sf" + slot + ".b"))))
                return true;
            var affected = enabled.Where(m => !String.IsNullOrEmpty(m.GameVariant) ||
                (m.DropInAssets != null && m.DropInAssets.Keys.Any(DropInMods.ChangesWorld)) ||
                (m.AssetRoot != null && File.Exists(Path.Combine(m.AssetRoot, "data", "main.scm"))))
                .Select(m => m.Name).Distinct(Names).ToArray();
            if (affected.Length == 0) return true;
            return confirm("Your existing saves may not work with these mods.\n\n" +
                String.Join(", ", affected.Take(6)) + (affected.Length > 6 ? " and more" : "") +
                "\n\nThese mods can change missions or the map. If you continue, start a new game and save in an empty slot. " +
                "Choose No to close without starting the game.\n\nStart the game with these mods?");
        }

        internal static void Save(List<Mod> mods, LaunchProfile selected, Dictionary<Mod, int> updates)
        {
            string path = Ini;
            var lines = File.ReadAllLines(path).ToList();
            int header = Start(lines);
            if (header < 0)
            {
                lines.Add("");
                lines.Add(Header);
                header = lines.Count - 1;
            }
            var keys = Keys(mods);
            var written = new HashSet<Mod>();
            Func<Mod,string> value = mod => {
                int priority;
                if (updates == null || !updates.TryGetValue(mod, out priority)) priority = mod.Priority;
                return (priority != 0 && !selected.Mods.Contains(mod.Id) ? "off," : "") + priority;
            };
            // Leave comments, missing folders, other presets and global options intact.
            foreach (int i in Rows(lines, header))
            {
                string key = Key(lines[i]);
                Mod mod;
                if (!keys.TryGetValue(key, out mod)) continue;
                if (!written.Add(mod)) throw new InvalidDataException("Duplicate mod " + key + " in " + Header);
                lines[i] = key + "=" + value(mod);
            }
            var additions = new List<string>();
            foreach (var mod in mods.Where(m => !written.Contains(m)))
            {
                string setting = value(mod);
                if (setting == "off," + ModPriorities.Default) continue;
                string folder = Path.GetFileName(mod.AssetRoot);
                Mod owner;
                string key = mod.RootFolder && keys.TryGetValue(folder, out owner) && owner == mod ? folder : mod.Id;
                additions.Add(key + "=" + setting);
            }
            lines.InsertRange(header + 1, additions.OrderBy(s => s, Names));
            RaceControl.Save(path, lines);
        }
    }
}
