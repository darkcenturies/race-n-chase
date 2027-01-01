using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Xml.Linq;

namespace GtaCollection
{
    static class CollectionModProfile
    {
        // Private paired libraries group files by subject. The original owner
        // still determines IDs, dependencies, native mounts and profile defaults.
        static IEnumerable<string> LibraryFolders(string directory, XElement catalog)
        {
            if (Directory.Exists(directory))
                foreach (string folder in Directory.EnumerateDirectories(directory)) yield return folder;
#if COLLECTION_PACKAGED
            if (catalog == null) yield break;
            string scope = Path.GetFileName(directory);
            foreach (var item in catalog.Elements("library").Where(e => (string)e.Attribute("scope") == scope))
            {
                string path = Path.GetDirectoryName(directory);
                foreach (string key in new[] { "section", "folder" })
                {
                    string name = (string)item.Attribute(key);
                    if (String.IsNullOrEmpty(name) || name != Path.GetFileName(name) ||
                        name.TrimEnd('.', ' ') != name || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
                        throw new InvalidDataException("Invalid library " + key);
                    path = Path.Combine(path, name);
                    if (Directory.Exists(path) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                        throw new InvalidDataException("Linked library folder: " + path);
                }
                if (Directory.Exists(path)) yield return path;
            }
#endif
        }

        // A pack owns one switch. Resolve the original folders so saved IDs, drop-in
        // hashes, native mounts and ordering remain identical to the unpacked layout.
        internal static IEnumerable<KeyValuePair<string, XElement>> Folders(string directory, XElement catalog = null)
        {
            var single = new XElement("single");
            var ids = new HashSet<string>();
            foreach (string folder in LibraryFolders(directory, catalog))
            {
                string manifest = Path.Combine(folder, "collection-pack.xml");
                if (!File.Exists(manifest))
                {
                    yield return new KeyValuePair<string, XElement>(folder, single);
                    continue;
                }
                var pack = XElement.Load(manifest);
                string id = (string)pack.Attribute("id") ?? "";
                if (pack.Name != "pack" || !id.StartsWith("pack-", StringComparison.Ordinal) ||
                    !Collection.ValidId(id) || !ids.Add(id) || String.IsNullOrWhiteSpace((string)pack.Attribute("name")) ||
                    !pack.Elements("part").Any() || (File.GetAttributes(folder) & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("Invalid content pack: " + manifest);
                foreach (var part in pack.Elements("part"))
                {
                    string name = (string)part.Attribute("folder") ?? "";
                    if (name.Length == 0 || name != Path.GetFileName(name) || name.TrimEnd('.', ' ') != name ||
                        name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
                        throw new InvalidDataException("Invalid pack member: " + manifest);
                    string child = Path.Combine(folder, name);
                    if (!Directory.Exists(child) || (File.GetAttributes(child) & FileAttributes.ReparsePoint) != 0)
                        throw new InvalidDataException("Missing or linked pack member: " + child);
                    yield return new KeyValuePair<string, XElement>(child, pack);
                }
            }
        }

        static string DisplayName(Mod mod)
        {
            string label;
            return Groups.Labels.TryGetValue(mod.PackId ?? mod.Id, out label) ? label : mod.PackName ?? mod.Name;
        }

        // These are menu groups, not physical folders. Installers, the engine and
        // portable exports continue to see the original member IDs and file paths.
        sealed class BetaPack
        {
            internal string Id, Name;
            internal Mod[] Members;
            internal string Other, OtherName;
            internal Mod[] Alternative;
            internal string Common, Secondary;

            internal string Current(HashSet<string> selection)
            {
                if (Members.Any(m => selection.Contains(m.Id))) return Id;
                if (Alternative.Any(m => selection.Contains(m.Id))) return Other;
                return null;
            }

            internal void Expand(HashSet<string> candidate, HashSet<string> previous)
            {
                bool main = candidate.Remove(Id);
                bool second = Other != null && candidate.Remove(Other);
                string before = Current(previous);
                // The native menu unchecks the other radar map immediately. For
                // other pairs the newly selected version wins on normal exit.
                string after = main ? Id : second ? Other : null;
                if (main && second) after = before == Other ? Id : before == Id ? Other : Secondary;
                var ids = Members.Concat(Alternative).Select(m => m.Id).ToList();
                if (Common != null) ids.Add(Common);
                candidate.ExceptWith(ids);
                if (before == after)
                    candidate.UnionWith(ids.Where(previous.Contains));
                else if (after != null)
                {
                    candidate.UnionWith((after == Id ? Members : Alternative).Select(m => m.Id));
                    if (Common != null) candidate.Add(Common);
                }
            }
        }

        internal static string MenuColours { get { return Collection.ResourceBindings.MenuRow; } }

        static class Groups
        {
            internal static readonly string[][] Rows = Collection.ModTable("groups").ToArray();
            internal static readonly Dictionary<string, string> Labels = Rows.Where(r => r.Length == 3 && r[0] == "label")
                .ToDictionary(r => r[1], r => r[2]);
#if INTEGRATED_BETA
            const string Layout = "integrated";
#else
            const string Layout = "legacy";
#endif
            internal static bool Applies(Edition edition)
            {
                return Rows.Any(r => r.Length == 2 && r[0] == "preset" && r[1] == edition.ContentPreset);
            }
            internal static bool Matches(string scope, Edition edition)
            {
                return scope == "all" || scope == Layout || scope == (edition.IsBetaStory ? "story" : "demo");
            }
            internal static HashSet<string> Parts(string kind)
            {
                return new HashSet<string>(Rows.Where(r => r.Length == 2 && r[0] == kind).SelectMany(r => r[1].Split(' ')));
            }
            internal static readonly string[] District = Rows.FirstOrDefault(r => r.Length == 3 && r[0] == "district");
            internal static readonly HashSet<string> Optional = new HashSet<string>(Rows.Where(r => r.Length == 3 &&
                r[0] == "optional" && (r[1] == "all" || r[1] == Layout)).SelectMany(r => r[2].Split(' ')));
            internal static readonly ILookup<string, string> Followers = Rows.Where(r => r.Length == 3 && r[0] == "follow")
                .ToLookup(r => r[1], r => r[2]);
        }

        static Func<Mod, string> MenuPack(Edition edition, List<Mod> mods)
        {
            var district = Groups.District;
            if (!Groups.Applies(edition) || district == null ||
                !mods.Any(m => m.PackId == district[1] && m.Scope == edition.ContentPreset))
                return m => m.PackId;
            var parts = new HashSet<string>(district[2].Split(' '));
            var separate = Groups.Parts("separate-story");
            return m => edition.IsBetaStory && separate.Contains(m.Id) ? m.Id :
                m.PackId ?? (m.Scope == edition.ContentPreset && parts.Contains(m.Id) ? district[1] : null);
        }

#if RNC_STANDALONE
        static IEnumerable<string> CityPreviews(Edition edition, List<Mod> mods, HashSet<string> selected)
        {
            var packs = Groups.Parts("preview-packs");
            var rules = Groups.Rows.Where(r => r.Length == 7 && r[0] == "preview").ToLookup(r => r[1]);
            HashSet<string> paused = null;
            foreach (var preview in mods.Where(m => m.RootFolder && rules.Contains(m.Id)))
            {
                if (preview.Priority == 0 || preview.DropInAssets == null) continue;
                bool enabled = selected.Contains(preview.Id);
                if (!enabled)
                {
                    if (paused == null) paused = PortableBeta.PausedParts(edition);
                    if (!paused.Contains(preview.Id)) continue;
                }
                Func<string, Mod> owner = id => mods.FirstOrDefault(m => m.Id == id && m.Priority != 0 &&
                    m.Scope == edition.ContentPreset && packs.Contains(m.PackId) &&
                    enabled == selected.Contains(id) && (enabled || paused.Contains(id)));
                var required = rules[preview.Id];
                if (preview.DropInAssets.Count == required.Select(r => r[2]).Distinct(StringComparer.OrdinalIgnoreCase).Count() &&
                    required.All(r => MatchesAsset(preview, r[2], r[3]) && MatchesAsset(owner(r[4]), r[5], r[6])))
                    yield return preview.Id;
            }
        }

        static bool MatchesAsset(Mod mod, string relative, string hash)
        {
            string path;
            if (mod == null || mod.DropInAssets == null || !mod.DropInAssets.TryGetValue(relative, out path)) return false;
            try { return FirstLaunch.Hash(path) == hash; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }
#endif

        // A linked preset exposes features. Keep the actual IDs in IncludeMods so
        // installers, priorities and the engine all see the same selected variants.
        static List<BetaPack> LinkedPacks(Edition edition, List<Mod> mods,
                                         HashSet<string> selected, Func<Mod, string> menuPack)
        {
#if INTEGRATED_BETA
            mods = mods.Where(m => !PortableBeta.RetiredPart(m.Id)).ToList();
#endif
            var packs = new List<BetaPack>();
            var claimed = new HashSet<string>();
            Action<string, string, string> add = (id, name, keys) =>
            {
                var wanted = new HashSet<string>(keys.Split(' '));
                var parts = mods.Where(m => wanted.Contains(menuPack(m) ?? m.Id)).ToArray();
                if (parts.Length == 0) return;
                if (mods.Any(m => m.Id == id && !parts.Contains(m)))
                    throw new InvalidDataException("Reserved Beta menu ID: " + id);
                packs.Add(new BetaPack { Id = id, Name = name, Members = parts });
                claimed.UnionWith(parts.Select(m => m.Id));
            };
            var hidden = Groups.Parts("hidden-story");
            foreach (var row in Groups.Rows.Where(r => r.Length == 5 && r[0] == "linked" && Groups.Matches(r[1], edition)))
            {
                string id = row[2] == "@menu" ? MenuColours : row[2];
                if (String.IsNullOrEmpty(id)) continue;
                string keys = row[4].Replace("@paint", Collection.E3Paint).Replace("@provider", Collection.BetaMenuColours)
                    .Replace("@district", Groups.District == null ? "" : Groups.District[2]);
#if RNC_STANDALONE
                if (keys.Contains("@previews")) keys = keys.Replace("@previews", String.Join(" ", CityPreviews(edition, mods, selected)));
#endif
                if (edition.IsBetaStory) keys += " " + String.Join(" ", Groups.Followers[id]);
                add(id, row[3], keys);
            }

            // Keep individual live switch IDs. Show added mods and enabled overrides
            // even if the collection has grown since the preset was created.
            foreach (var group in mods.Where(m => !claimed.Contains(m.Id)).GroupBy(m => menuPack(m) ?? m.Id))
            {
                var first = group.First();
                if (!group.Any(m => selected.Contains(m.Id)) &&
                    ((first.Scope != edition.ContentPreset && first.Scope != edition.Name && first.Scope != "shared") ||
                     (edition.IsBetaStory && hidden.Contains(group.Key))))
                    continue;
                packs.Add(new BetaPack { Id = group.Key, Name = DisplayName(first), Members = group.ToArray() });
            }
            return packs;
        }

        // First enable on an installation without a saved choice. Never enable
        // competing variants, an optional delay or extra vehicle effects together.
        static IEnumerable<string> RestoreParts(string[] ids, HashSet<string> paused)
        {
            var restore = ids.Where(paused.Contains).ToArray();
            if (restore.Length != 0) return restore;
            var defaults = ids.Where(id => !Groups.Optional.Contains(id)).ToArray();
            return defaults.Length != 0 ? defaults : ids.Take(1);
        }

        static void ChangeLinked(Edition edition, List<Mod> mods, HashSet<string> requested,
                                 HashSet<string> selected, Func<Mod, string> menuPack, bool preview, Dictionary<Mod, int> updated)
        {
            var packs = LinkedPacks(edition, mods, selected, menuPack);
            if (requested.Except(packs.Select(p => p.Id)).Any())
                throw new InvalidDataException("The Beta menu changed. Reopen it before saving.");
            Action<HashSet<string>, HashSet<string>, HashSet<string>> apply = (paused, story, storyPaused) => {
                foreach (var pack in packs)
                {
                    bool enable = requested.Contains(pack.Id);
                    var ids = pack.Members.Select(m => m.Id).ToArray();
                    if (enable == ids.Any(selected.Contains)) continue;
                    if (enable)
                    {
                        selected.UnionWith(RestoreParts(ids, paused));
                    }
                    else
                    {
                        paused.ExceptWith(ids);
                        paused.UnionWith(ids.Where(selected.Contains));
                        selected.ExceptWith(ids);
                    }
                    if (enable) paused.ExceptWith(ids);
                    if (preview || edition.IsBetaStory) continue;
                    foreach (string extra in Groups.Followers[pack.Id])
                    {
                        if (enable && storyPaused.Remove(extra)) story.Add(extra);
                        if (!enable && story.Remove(extra)) storyPaused.Add(extra);
                    }
                }
                Collection.Resolve(edition, mods, selected);
            };
            if (preview) apply(PortableBeta.PausedParts(edition), null, null);
            else PortableBeta.Save(edition, selected, mods, apply, updated);
        }

        static List<BetaPack> BetaPacks(Edition edition, List<Mod> mods, Func<Mod, string> menuPack)
        {
            var packs = new List<BetaPack>();
            if (!Groups.Applies(edition)) return packs;
            var available = mods.Where(m => menuPack(m) == null && (m.Scope == edition.ContentPreset ||
                m.Scope == edition.Name || m.Scope == "shared")).ToDictionary(m => m.Id);
            Func<string, Mod[]> parts = keys => keys.Replace("@paint", Collection.E3Paint).Split(' ')
                .Where(available.ContainsKey).Select(key => available[key]).ToArray();
            foreach (var row in Groups.Rows)
            {
                if (row.Length == 5 && (row[0] == "single" || row[0] == "complete") && Groups.Matches(row[1], edition))
                {
                    var members = parts(row[4]);
                    if (edition.IsBetaStory)
                        members = members.Where(m => !Groups.Rows.Any(r => r.Length == 3 && r[0] == "exclude-story" &&
                            m.Id == r[1] && m.Needs == r[2])).ToArray();
                    if (members.Length == 0 || (row[0] == "complete" && members.Length != row[4].Split(' ').Length)) continue;
                    packs.Add(new BetaPack { Id = row[2], Name = row[3], Members = members, Alternative = new Mod[0] });
                }
                if (row.Length != 10 || row[0] != "pair") continue;
                var first = parts(row[3]);
                var second = parts(row[6]);
                if (first.Length != 0 && second.Length != 0)
                    packs.Add(new BetaPack { Id = row[1], Name = row[2], Members = first, Other = row[4],
                        OtherName = row[5], Alternative = second, Secondary = row[7],
                        Common = available.ContainsKey(row[8]) ? row[8] : null });
                else if (row[9] != "-" && first.Length + second.Length != 0)
                    packs.Add(new BetaPack { Id = row[1], Name = row[9], Members = first.Concat(second).ToArray(),
                        Alternative = new Mod[0] });
            }
            foreach (var pack in packs)
                foreach (string id in new[] { pack.Id, pack.Other })
                    if (id != null && id.StartsWith("pack-", StringComparison.Ordinal) &&
                        mods.Any(m => m.Id == id || m.PackId == id))
                        throw new InvalidDataException("Reserved Beta menu ID: " + id);
            return packs;
        }

        static bool OptionalUi(System.Xml.Linq.XElement row)
        {
            string id = (string)row.Attribute("id");
            return Collection.Launcher.Optional(id);
        }

        internal static void Stage(string scratch, Edition edition, List<Mod> mods, LaunchProfile selected,
                                   System.Threading.Tasks.Task<Action<string>> pending = null)
        {
            var publish = pending == null ? PrepareCatalog(edition, mods, selected) : pending.GetAwaiter().GetResult();
            publish(scratch);
        }

        internal static Action<string> PrepareCatalog(Edition edition, List<Mod> mods, LaunchProfile selected)
        {
            var catalog = new List<string>();
            var used = new Dictionary<string, int>();
            // Look up sibling defaults without scanning, importing, or validating their game assets.
            var bundled = ReleaseData.Read(Collection.Root, "bundled-mods.xml");
            var known = bundled != null ? bundled.Elements("mod").Select(row => new Mod {
                Previous = row.Elements("previous").ToArray(), DefaultIn = OptionalUi(row) ? null : (string)row.Attribute("defaultIn"),
                Id = (string)row.Attribute("id"), Scope = (string)row.Attribute("scope"),
                AutoEnableDropIn = (bool?)row.Attribute("autoEnableDropIn") == true,
                NativeFolder = (string)row.Attribute("nativeFolder") ?? "",
                NativeFeature = (string)row.Attribute("feature") ?? "",
                ComponentOf = (string)row.Attribute("componentOf") ?? "",
                DefaultEnabled = !OptionalUi(row) && ((bool?)row.Attribute("defaultEnabled") ?? false),
                ReplacesModernCatalina = (bool?)row.Attribute("replacesModernCatalina") ?? false,
            }).ToList() : new List<Mod>();
            var knownIds = new HashSet<string>(known.Select(m => m.Id));
            foreach (Mod mod in mods)
                if (knownIds.Add(mod.Id)) known.Add(mod);
            for (int i = 0; i < Collection.Editions.Length; ++i)
            {
                Edition preset = Collection.Editions[i];
#if PORTABLE_BETA
                if (!Groups.Applies(preset)) continue;
#endif
                // An edition can be installed on its own. Uninstalled editions have no badges.
                var available = preset.Engine == edition.Engine ? mods : known.Where(m => m.Scope == "shared" || m.Scope == preset.Name || m.Scope == preset.ContentPreset).ToList();
                if (!available.Any(m => m.Id == preset.DefaultMod)) continue;
                LaunchProfile profile;
                try {
                    var content = Collection.ContentEdition(preset);
                    profile = content == edition ? selected : Collection.ReadProfile(content, available, true);
                }
                catch (InvalidDataException) { if (preset.Name == edition.Name) throw; else continue; }
                foreach (string id in profile.Mods)
                {
                    int mask;
                    used.TryGetValue(id, out mask);
                    used[id] = mask | (1 << i);
                }
            }
            catalog.Add("edition\t" + Array.IndexOf(Collection.Editions, edition));
            var owners = new Dictionary<string, string>();
            var labels = new Dictionary<string, string>();
            var variants = new HashSet<string>();
            var common = new HashSet<string>();
            var active = new HashSet<string>();
            var menuPack = MenuPack(edition, mods);
            bool linked = PortableBeta.Active(edition);
            var paused = linked ? PortableBeta.PausedParts(edition) : null;
            foreach (var pack in linked ? LinkedPacks(edition, mods, selected.Mods, menuPack) :
                BetaPacks(edition, mods, menuPack))
            {
                foreach (var part in pack.Members) owners.Add(part.Id, pack.Id);
                labels.Add(pack.Id, pack.Name);
                if (pack.Other == null) continue;
                foreach (var part in pack.Alternative) owners.Add(part.Id, pack.Other);
                labels.Add(pack.Other, pack.OtherName);
                variants.Add(pack.Id);
                variants.Add(pack.Other);
                if (pack.Common != null) common.Add(pack.Common);
                var current = pack.Current(selected.Mods);
                if (current != null) active.Add(current);
            }
            Func<Mod, string> key = m => owners.ContainsKey(m.Id) ? owners[m.Id] : menuPack(m) ?? m.Id;
            var hidden = Groups.Parts("hidden-demo");
            var switches = mods.Where(m => linked ? owners.ContainsKey(m.Id) : !common.Contains(m.Id) &&
                (!Groups.Applies(edition) || edition.IsBetaStory ||
                 !hidden.Contains(m.Id) || selected.Mods.Contains(m.Id))).GroupBy(key);
            Func<IGrouping<string, Mod>, string> title = g => labels.ContainsKey(g.Key) ? labels[g.Key] :
                DisplayName(g.FirstOrDefault(m => m.PackId == g.Key) ?? g.First());
            foreach (var group in switches.OrderBy(title, StringComparer.OrdinalIgnoreCase))
            {
                Mod mod = group.First();
                string name = title(group);
                bool variant = variants.Contains(group.Key);
                bool enabled = variant ? active.Contains(group.Key) : group.Any(m => selected.Mods.Contains(m.Id));
                int priority = group.All(m => m.Priority == mod.Priority) ? mod.Priority : ModPriorities.Default;
                if (priority == 0) enabled = false;
                if (!linked && !variant && enabled && group.Any(m => !selected.Mods.Contains(m.Id))) name += " (partial)";
                catalog.Add("mod\t" + group.Key + "\t" + (enabled ? "1" : "0") + "\t" + Label(name));
                catalog.Add("priority\t" + group.Key + "\t" + priority);
                int mask = 0;
                foreach (var member in group)
                {
                    int bits;
                    if (used.TryGetValue(member.Id, out bits)) mask |= bits;
                }
                // A pack can own an internal prerequisite (the flight cabin
                // needs intercity travel). Only external prerequisites need a row.
                if (linked)
                {
                    // Report a group as waiting only if all selected (or
                    // restored) members need the same external switch.
                    var parts = enabled ? selected.Mods :
                        new HashSet<string>(RestoreParts(group.Select(m => m.Id).ToArray(), paused));
                    var external = group.Where(m => parts.Contains(m.Id)).Select(m =>
                        (m.Dependencies ?? new string[0]).Concat(new[] { m.Needs })
                        .Where(id => !String.IsNullOrEmpty(id) && owners.ContainsKey(id))
                        .Select(id => owners[id]).Where(id => id != group.Key).Distinct())
                        .Aggregate((a, b) => a.Intersect(b));
                    catalog.Add("info\t" + group.Key + "\t" + mask + "\t" + String.Join(",", external));
                    continue;
                }
                if (edition.IsClean && edition.Engine == "re3")
                {
                    var external = group.SelectMany(m => (m.Dependencies ?? new string[0]).Concat(new[] { m.Needs }))
                        .Where(id => !String.IsNullOrEmpty(id)).Select(id => mods.FirstOrDefault(m => m.Id == id))
                        .Where(m => m != null).Select(key).Where(id => id != group.Key).Distinct();
                    catalog.Add("info\t" + group.Key + "\t" + mask + "\t" + String.Join(",", external));
                    continue;
                }
                var needs = group.Select(m => m.Needs).Where(n => !group.Any(m => m.Id == n)).Distinct().ToList();
                string need = needs.Count == 1 ? needs[0] : "";
                Mod dependency = mods.FirstOrDefault(m => m.Id == need);
                catalog.Add("info\t" + group.Key + "\t" + mask + "\t" + (dependency == null ? need : key(dependency)));
            }
            return scratch => {
                File.WriteAllLines(Path.Combine(scratch, "collection-mod-catalog.txt"), catalog);
#if INTEGRATED_BETA && !RNC_PLAYER
                // A menu row can own many independently mounted IDs.
                if (linked && DirectBeta.Verify && Environment.GetEnvironmentVariable("BETA_LIVE_CHECK") == "1")
                    File.WriteAllLines(Path.Combine(scratch, "verify-owners.txt"),
                        owners.Select(pair => pair.Value + "\t" + pair.Key));
#endif
            };
        }

        internal static string Label(string text)
        {
            // The pinned frontends use the classic font's single-byte glyphs.
            return string.Concat(text.Normalize(NormalizationForm.FormD)
                .Where(ch => CharUnicodeInfo.GetUnicodeCategory(ch) != UnicodeCategory.NonSpacingMark)
                .Select(ch => ch >= ' ' && ch <= '~' ? ch : ' '));
        }

        internal static string[] LiveMembers(Edition edition, List<Mod> mods, LaunchProfile snapshot, string id)
        {
            if (!PortableBeta.Active(edition))
            {
                var menuPack = MenuPack(edition, mods);
                var members = mods.Where(m => (menuPack(m) ?? m.Id) == id).Select(m => m.Id).ToArray();
                if (members.Length == 0) throw new InvalidDataException("Unknown live mod " + id);
                return members;
            }
            var pack = LinkedPacks(edition, mods, snapshot.Mods, MenuPack(edition, mods)).Single(p => p.Id == id);
            return pack.Members.Select(m => m.Id).ToArray();
        }

        internal static bool Commit(string scratch, Edition edition, List<Mod> available)
        {
            if (!File.Exists(Path.Combine(scratch, "collection-mod-changes.txt"))) return false;
            MenuSelection(scratch, edition, available, null);
            return true;
        }

        // The menu writes a complete selection every time. Always expand it against
        // the launch snapshot so an off/on cycle restores the same partial packs.
        internal static LaunchProfile MenuSelection(string scratch, Edition edition, List<Mod> available,
                                                    LaunchProfile snapshot, bool previewPriorities = false)
        {
            string path = Path.Combine(scratch, "collection-mod-changes.txt");
            if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                throw new InvalidDataException("Linked mod selection.");
            var lines = File.ReadAllLines(path);
            if (lines.LastOrDefault() != "# complete")
                throw new InvalidDataException("Mod Configuration could not finish saving the mod list.");
            var changes = lines.Take(lines.Length - 1).ToArray();
            var candidate = Collection.ParseProfile(changes.Where(s => !s.StartsWith("# priority\t")), edition);
            bool preview = snapshot != null;
            var previous = preview ? new LaunchProfile(new HashSet<string>(snapshot.Mods)) :
                Collection.ReadProfile(edition, available, true);
            var menuPack = MenuPack(edition, available);
            var updated = new Dictionary<Mod, int>();
            var edits = changes.Where(s => s.StartsWith("# priority\t")).ToList();
            if (edits.Count != 0)
            {
                var groups = PortableBeta.Active(edition) ?
                    LinkedPacks(edition, available, previous.Mods, menuPack).ToDictionary(p => p.Id, p => p.Members.ToArray()) :
                    available.GroupBy(m => menuPack(m) ?? m.Id).ToDictionary(g => g.Key, g => g.ToArray());
                foreach (string edit in edits)
                {
                    var fields = edit.Split('\t');
                    int value;
                    if (fields.Length != 3 || !groups.ContainsKey(fields[1]) ||
                        !int.TryParse(fields[2], out value) || value < 0 || value > 100)
                        throw new InvalidDataException("Invalid mod priority");
                    if (value == 0) candidate.Mods.Remove(fields[1]);
                    foreach (Mod part in groups[fields[1]])
                    {
                        if (updated.ContainsKey(part)) throw new InvalidDataException("Duplicate priority");
                        updated.Add(part, value);
                    }
                }
            }
            // Only detached copies used by the live resolver receive preview
            // priorities. The launch snapshot and the saved INI stay unchanged.
            if (preview && previewPriorities)
                foreach (var edit in updated) edit.Key.Priority = edit.Value;
            if (PortableBeta.Active(edition))
            {
                ChangeLinked(edition, available, candidate.Mods, previous.Mods, menuPack, preview, updated);
                if (!preview) foreach (var edit in updated) edit.Key.Priority = edit.Value;
                return previous;
            }
            var skipStory = Groups.Parts("skip-story");
            foreach (var group in available.GroupBy(menuPack).Where(g => g.Key != null))
            {
                bool enabled = candidate.Mods.Remove(group.Key);
                var members = group.Select(m => m.Id).ToArray();
                candidate.Mods.ExceptWith(members);
                // Editing an unrelated option must preserve an old, mixed selection.
                if (!enabled) continue;
                if (members.Any(previous.Mods.Contains))
                    candidate.Mods.UnionWith(members.Where(previous.Mods.Contains));
                else
                    // Story can use the loading screens without bypassing its frontend.
                    candidate.Mods.UnionWith(members.Where(id => !edition.IsBetaStory || !skipStory.Contains(id)));
            }
            foreach (var pack in BetaPacks(edition, available, menuPack))
                pack.Expand(candidate.Mods, previous.Mods);
            if (!preview)
            {
#if RNC_STANDALONE
                if (edition.IsClean)
                {
                    Collection.Resolve(edition, available, candidate.Mods);
                    ModPresets.Save(available, candidate, updated);
                }
                else
#endif
                {
                    Collection.SaveProfile(edition, available, candidate);
                    if (updated.Count > 0) ModPriorities.SaveChanges(edition, updated);
                }
                foreach (var edit in updated) edit.Key.Priority = edit.Value;
            }
            return candidate;
        }
    }
}
