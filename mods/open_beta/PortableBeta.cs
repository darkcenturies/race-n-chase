using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace GtaCollection
{
    // The portable pair and a linked desktop Collection use the same parent and child sections.
    static class PortableBeta
    {
#if PORTABLE_BETA
        internal static readonly string User = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Race-n-Chase", "III Beta");
        static readonly string Ini = Path.Combine(Collection.Root, "modloader", "modloader.ini");
#else
        static readonly string User = Path.Combine(Collection.Root, "profiles");
#if RNC_STANDALONE
        static string Ini { get { return RaceControl.PathBeside(AppDomain.CurrentDomain.BaseDirectory); } }
#else
        static readonly string Ini = Path.Combine(User, "Beta.ini");
#endif
#endif
        internal static bool Active(Edition edition)
        {
            if (edition.ContentPreset != "GTA III Beta") return false;
#if PORTABLE_BETA
            return true;
#else
            return File.Exists(Ini);
#endif
        }

        static readonly HashSet<string> Local = new HashSet<string> {
            "iii-beta-demo", "e3-startup", "e3-logo", "beta-joey", "beta-darkel", "beta-marty", "beta-scene-skip", "beta-credits",
            "beta-paramedic", "beta-campus-heights", "beta-love-butler", "beta-luigis-girls",
            "beta-ps2-dialogue", "beta-story-cars", "e3-loading", "story-blue-loading"
        };

#if INTEGRATED_BETA
        // Retired only from the linked Open Beta editions. Shared Collection
        // installs still need the native character files for other campaigns.
        static readonly HashSet<string> Retired = new HashSet<string> {
            "beta-twin-towers", "e3-bare-staunton", "beta-no-vegetation", PixelGfx.ModId,
            "valkyrie-beta-character-pack", "g2k-beta-catalina", "valkyrie-sa-characters", "g2k-sa-catalina"
        };

        internal static bool RetiredPart(string id) { return Retired.Contains(id); }
#endif

        internal static string Folder(string name)
        {
            // In-place upgrades must keep using existing save variants.
            string old = Path.Combine(Collection.Root, "profiles", name);
            return Directory.Exists(old) ? old : Path.Combine(User, name);
        }

        static string Child(Edition edition) { return edition.IsBetaStory ? "Story" : "Demo"; }
        const string TreadMarker = "# original-tread-v1";
        const string StoryLogoMarker = "# story-logo-v1";
        static string Key(string profile, string section)
        {
#if RNC_STANDALONE
            return "[OpenBeta." + profile + "." + section + "]";
#else
            return "[Profiles." + profile + "." + section + "]";
#endif
        }

        static IEnumerable<string> Section(IEnumerable<string> lines, string profile, string section)
        {
            string key = Key(profile, section);
            bool inside = false;
            foreach (string row in lines)
            {
                string s = row.Trim();
                if (s.StartsWith("[")) inside = String.Equals(s, key, StringComparison.OrdinalIgnoreCase);
                else if (inside && s.Length != 0 && !s.StartsWith(";") && !s.StartsWith("#"))
                    yield return s.Split(';')[0].Trim();
            }
        }

        internal static HashSet<string> PausedParts(Edition edition)
        {
            var lines = File.ReadAllLines(Ini);
            return new HashSet<string>(Section(lines, "Beta", "PausedMods")
                .Concat(Section(lines, Child(edition), "PausedMods")));
        }

        static void Set(List<string> lines, string profile, string section, IEnumerable<string> values)
        {
            string key = Key(profile, section);
            int i = lines.FindIndex(l => String.Equals(l.Trim(), key, StringComparison.OrdinalIgnoreCase));
            if (i < 0) { i = lines.Count; lines.Add(key); }
            int start = ++i;
            while (i < lines.Count && !lines[i].TrimStart().StartsWith("[")) ++i;
            lines.RemoveRange(start, i - start);
            lines.InsertRange(start, values.OrderBy(x => x, StringComparer.Ordinal).Concat(new[] { "" }));
        }

#if PORTABLE_BETA
        internal static IDisposable Presence(int pid)
        {
            // Keep optional activity independent of game startup and save handling.
            try
            {
                return BetaPresence.Start(Section(File.ReadAllLines(Ini), "Beta", "Discord"),
                    pid);
            }
            catch (IOException) { return null; }
            catch (UnauthorizedAccessException) { return null; }
        }

#endif
        internal static void Prepare(Edition edition)
        {
            Directory.CreateDirectory(User);
            if (!File.Exists(Ini)) throw new FileNotFoundException("Missing shared Beta settings.", Ini);
            ValidateParent(edition, File.ReadAllLines(Ini));
        }

        static void ValidateParent(Edition edition, string[] lines)
        {
            if (!Section(lines, Child(edition), "Config").Any(s =>
                s.Replace(" ", "").Equals("Parents=Beta", StringComparison.OrdinalIgnoreCase)) ||
                !lines.Any(s => s.Trim().Equals(Key("Beta", "IncludeMods"), StringComparison.OrdinalIgnoreCase)))
                throw new InvalidDataException("Missing Beta parent for " + Child(edition) + " in " + Ini);
        }

        static bool TrackFolder(Mod mod)
        {
#if PORTABLE_BETA
            return mod.RootFolder;
#else
            return mod.RootFolder || (mod.AutoEnableDropIn && mod.Scope == "GTA III Beta");
#endif
        }

        internal static LaunchProfile Selection(Edition edition, List<Mod> available, bool configure)
        {
            var lines = File.ReadAllLines(Ini);
            ValidateParent(edition, lines);
            var ids = new HashSet<string>();
            foreach (string scope in new[] { "Beta", Child(edition) })
                foreach (string entry in Section(lines, scope, "IncludeMods"))
                {
                    string id = entry.Split('=')[0].Trim();
#if INTEGRATED_BETA
                    if (RetiredPart(id)) continue;
                    if (id == CollectionModProfile.MenuColours) id = Collection.BetaMenuColours;
#endif
                    // Accept the old child entry on upgrade. Save writes it to Beta.
                    if (id == "extended-manual-reload" && scope != "Beta")
                    {
                        ids.Add(id);
                        continue;
                    }
                    // Earlier paired INIs stored the E3 override in the shared parent.
                    if (scope == "Beta" && id == "e3-loading")
                    {
                        if (!edition.IsBetaStory) ids.Add(id);
                        continue;
                    }
                    if (!Collection.ValidId(id) || Local.Contains(id) == (scope == "Beta"))
                        throw new InvalidDataException("Misplaced or invalid " + scope + " selection: " + id);
                    ids.Add(id);
                }
            // Remember disabled loose folders separately from the shared include list.
            var seen = new HashSet<string>(Section(lines, "Beta", "KnownFolders"));
            ids.RemoveWhere(id => id.StartsWith("loose-vehicle-", StringComparison.Ordinal) && !available.Any(m => m.Id == id));
            if (configure) ids.IntersectWith(available.Select(m => m.Id));
            var selected = new LaunchProfile(ids);
            // Existing shared presets predate the Story switch. Migrate once,
            // preserving an explicit off choice and any saved paused component.
            if (edition.IsBetaStory && !lines.Any(line => line.Trim() == StoryLogoMarker) &&
                available.Any(mod => mod.Id == "e3-logo" && mod.DefaultEnabled) &&
                !Section(lines, "Story", "PausedMods").Contains("e3-logo") && ids.Add("e3-logo"))
                selected.HasNewDropIns = true;
            if (!lines.Any(line => line.Trim() == "# loading-hold-v1") &&
                available.Any(mod => mod.Id == "e3-loading-hold"))
            {
                ids.Add("e3-loading-hold");
                selected.HasNewDropIns = true;
            }
            foreach (var mod in available.Where(m => TrackFolder(m) && !seen.Contains(m.Id)))
            {
#if INTEGRATED_BETA
                // Keep the stock menu on first discovery, even without KnownFolders.
                // Explicit choices already read from IncludeMods still take priority.
                if (RetiredPart(mod.Id) || mod.Id == Collection.BetaMenuColours) continue;
#endif
                ids.Add(mod.Id);
                selected.HasNewDropIns = true;
            }
            // Older presets darkened the shared tread until its detail was lost.
            // Apply the new default once, so later manual choices survive.
            if (!lines.Any(line => line.Trim() == TreadMarker) && ids.Remove("dark-wheels"))
                selected.HasNewDropIns = true;
            return selected;
        }

        static void Edit(Action<List<string>> change)
        {
            using (File.Open(Path.Combine(User, "settings.lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None))
            {
                var lines = File.ReadAllLines(Ini).ToList();
                change(lines);
                string temp = Ini + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try
                {
                    File.WriteAllLines(temp, lines, new UTF8Encoding(false));
                    File.Replace(temp, Ini, null);
                }
                finally { if (File.Exists(temp)) File.Delete(temp); }
            }
        }

        internal static void Save(Edition edition, HashSet<string> selection, List<Mod> available,
            Action<HashSet<string>, HashSet<string>, HashSet<string>> change = null, Dictionary<Mod, int> priorities = null)
        {
            Edit(lines => {
                // A Story menu edit must not erase the Demo choice in a legacy INI.
                if (edition.IsBetaStory && Section(lines, "Beta", "IncludeMods").Contains("e3-loading"))
                    Set(lines, "Demo", "IncludeMods", Section(lines, "Demo", "IncludeMods").Concat(new[] { "e3-loading" }).Distinct().ToArray());
                if (change != null)
                {
                    // Paused parts are excluded from the effective preset and the
                    // packager. Restore them only on an explicit switch change.
                    var paused = new HashSet<string>(Section(lines, "Beta", "PausedMods"));
                    paused.UnionWith(Section(lines, Child(edition), "PausedMods"));
                    var story = new HashSet<string>(Section(lines, "Story", "IncludeMods"));
                    var storyPaused = new HashSet<string>(Section(lines, "Story", "PausedMods"));
                    change(paused, story, storyPaused);
                    Set(lines, "Beta", "PausedMods", paused.Where(id => !Local.Contains(id)));
                    Set(lines, Child(edition), "PausedMods", paused.Where(Local.Contains));
                    if (!edition.IsBetaStory)
                    {
                        Set(lines, "Story", "IncludeMods", story);
                        Set(lines, "Story", "PausedMods", storyPaused);
                    }
                }
                if (!lines.Any(line => line.Trim() == TreadMarker))
                {
                    if (!selection.Contains("dark-wheels") && available.Any(m => m.Id == "dark-wheels"))
                        Set(lines, "Beta", "PausedMods", Section(lines, "Beta", "PausedMods")
                            .Concat(new[] { "dark-wheels" }).Distinct().ToArray());
                    lines.Add(TreadMarker);
                }
                if (priorities != null)
                    SetPriorities(lines, edition, priorities.ToDictionary(p => p.Key.Id, p => p.Value, StringComparer.OrdinalIgnoreCase));
                var folders = available.Where(TrackFolder).Select(m => m.Id).ToArray();
                if (folders.Length != 0 || lines.Contains(Key("Beta", "KnownFolders")))
                    Set(lines, "Beta", "KnownFolders", folders);
                Set(lines, "Beta", "IncludeMods", selection.Where(id => !Local.Contains(id)));
                Set(lines, Child(edition), "IncludeMods", selection.Where(Local.Contains));
                if (edition.IsBetaStory && available.Any(mod => mod.Id == "e3-logo") &&
                    !lines.Any(line => line.Trim() == StoryLogoMarker))
                    lines.Add(StoryLogoMarker);
                if (!lines.Any(line => line.Trim() == "# loading-hold-v1"))
                    lines.Add("# loading-hold-v1");
            });
        }

        internal static IEnumerable<string> Priorities(Edition edition)
        {
            var lines = File.ReadAllLines(Ini);
            return Section(lines, "Beta", "Priority").Concat(Section(lines, Child(edition), "Priority")
                .Where(s => Local.Contains(s.Split('=')[0].Trim())));
        }

        internal static void SetPriorities(Edition edition, Dictionary<string,int> values)
        {
            Edit(lines => SetPriorities(lines, edition, values));
        }

        static void SetPriorities(List<string> lines, Edition edition, Dictionary<string, int> values)
        {
            foreach (var group in values.GroupBy(pair => Local.Contains(pair.Key) ? Child(edition) : "Beta"))
            {
                var entries = Section(lines, group.Key, "Priority")
                    .Where(s => !values.ContainsKey(s.Split('=')[0].Trim())).ToList();
                entries.AddRange(group.Select(p => p.Key + "=" + p.Value));
                Set(lines, group.Key, "Priority", entries);
            }
        }
    }
}
