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

        static readonly Dictionary<string, string> Labels = LoadLabels();

        static Dictionary<string, string> LoadLabels()
        {
            using (var stream = typeof(CollectionModProfile).Assembly.GetManifestResourceStream("menu-labels.xml"))
                return stream == null ? new Dictionary<string, string>() : XElement.Load(stream).Elements("mod")
                    .ToDictionary(e => (string)e.Attribute("id"), e => (string)e.Attribute("name"));
        }

        static string DisplayName(Mod mod)
        {
            string label;
            return Labels.TryGetValue(mod.PackId ?? mod.Id, out label) ? label : mod.PackName ?? mod.Name;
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

        const string City = "pack-beta-city";
        internal static string MenuColours { get { return Collection.ResourceBindings.MenuRow; } }
        const string Heights = "beta-campus-heights";
        static readonly HashSet<string> CityParts = new HashSet<string> {
            "beta-fulger-portland", "beta-chinatown-green", "beta-chinatown-terraces",
            "loose-vehicle-40340730fef489cc8a3e", // Ammu-Nation frontage
            "e3-mask-statue", "torrington-early-hq", "beta-street-newspaper",
            "e3-elevated-railway", "e3-silver-train"
        };

        // Extend the district pack only in the menu. Keep the individual file
        // owners for load priority, saved selections and external prerequisites.
        static Func<Mod, string> MenuPack(Edition edition, List<Mod> mods)
        {
            if (edition.ContentPreset != "GTA III Beta" ||
                !mods.Any(m => m.PackId == City && m.Scope == edition.ContentPreset))
                return m => m.PackId;
            // Story uses its blue screens with the shared loading delay. Leaving
            // the delay in the Demo-only pack makes that row vanish when disabled.
            return m => edition.IsBetaStory && (m.Id == "e3-loading-hold" || m.Id == "e3-logo") ? m.Id :
                m.PackId ?? (m.Scope == edition.ContentPreset && CityParts.Contains(m.Id) ? City : null);
        }

#if RNC_STANDALONE
        // Two early drop-ins now ship inside the district files. Keep the original
        // folders and priorities for Retail, downgrades and user-edited libraries.
        // Only absorb a preview if all its owners are selected (or paused) with it.
        static IEnumerable<string> CityPreviews(Edition edition, List<Mod> mods, HashSet<string> selected)
        {
            const string tunnel = "loose-vehicle-af634cd05c107dc24f46";
            const string garage = "loose-vehicle-493c09d6b534f64d35cd";
            const string tiles = "e10a53a8bd1e5161d6141f3e8ad21757c201518497e6d9c23e97aa141159aaa5";
            const string shutter = "e72974ea7c4cd53502568ac3b3c0d4902a8f9f27b29ea8705adcc35dbf606676";
            const string collision = @"data\maps\industne\industne.col";
            HashSet<string> paused = null;
            foreach (var preview in mods.Where(m => m.RootFolder && (m.Id == tunnel || m.Id == garage)))
            {
                if (preview.Priority == 0 || preview.DropInAssets == null) continue;
                bool enabled = selected.Contains(preview.Id);
                if (!enabled)
                {
                    if (paused == null) paused = PortableBeta.PausedParts(edition);
                    if (!paused.Contains(preview.Id)) continue;
                }
                Func<string, Mod> owner = id => mods.FirstOrDefault(m => m.Id == id && m.Priority != 0 &&
                    m.Scope == edition.ContentPreset && (m.PackId == City || m.PackId == "pack-portland-final") &&
                    enabled == selected.Contains(id) && (enabled || paused.Contains(id)));
                if (preview.Id == tunnel && preview.DropInAssets.Count == 1 &&
                    MatchesAsset(preview, "luigiclubout.dff", tiles) &&
                    MatchesAsset(owner("loose-vehicle-f29251e8cba31092c0cb"), "luigiclubout.dff", tiles))
                    yield return tunnel;
                // Verify both the separate preview record and the merged district
                // archive containing it. A modified archive keeps its own switch.
                if (preview.Id == garage && preview.DropInAssets.Count == 2 &&
                    MatchesAsset(preview, "franksclbase.dff", shutter) &&
                    MatchesAsset(owner("beta-fulger-portland"), "franksclbase.dff", shutter) &&
                    MatchesAsset(preview, @"collision-overlays\" + collision,
                        "6f7f374c8a58d8569081aebd4eed7447a51bf35b231219e8560c25f1436783b3") &&
                    MatchesAsset(owner("beta-st-marks-terraces"), collision,
                        "9a569bc95e5c16059be169883d8ce59982e3d0aad73f2935efac322c8b21e5bf"))
                    yield return garage;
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
#if INTEGRATED_BETA
            // Merge menu ownership only. Keep the individual file priorities,
            // prerequisites and paused subset for both profiles. Mixed Lighting
            // contains City geometry, including the Oicho-Kabu replacement.
#if RNC_STANDALONE
            var previews = String.Join(" ", CityPreviews(edition, mods, selected));
#else
            const string previews = "";
#endif
            add(City, "City & Roads", City + " pack-portland-final " + String.Join(" ", CityParts) +
                " beta-hepburn-corner beta-portland-finishes beta-chinatown-square beta-st-marks-terraces" +
                " beta-portland-v2-props beta-terrace-market beta-bedford-avenue-e3 beta-bedford-avenue-trees" +
                " beta-campus-courtyard beta-cs12 beta-campus-ground beta-campus-materials beta-campus-roofs" +
                " beta-campus-south beta-campus-tower-roof beta-mixed-lighting loose-vehicle-234eb051e35f5d47fbd7 " + previews);
            if (MenuColours.Length != 0) add(MenuColours, "Beta Menu Colours", Collection.BetaMenuColours);
            // The integrated player can change the timecycle and each visual
            // effect independently. Leave them unclaimed for the individual
            // rows below. Keep older, optional Early Weather choices intact.
            add("pack-beta-world", "World Appearance", "e3-particles e3-water alpha-weather");
#else
            add(City, "Beta Liberty City", City);
            add("pack-beta-vegetation", "Vegetation", "e3-bare-staunton beta-no-vegetation");
            add("pack-beta-world", "World Appearance", "e3-weather e3-colour-filter e3-light-glows " +
                "e3-lit-tiles beta-no-light-streaks e3-particles e3-water alpha-weather");
#endif
            add("pack-beta-cast", "Beta Cast", Collection.BetaCast + " " + Collection.DonaldLove +
                " beta-eight-outfit beta-alpha-misty beta-keep-outfit story-catalina-black valkyrie-beta-tv-catalina" +
                (edition.IsBetaStory ? " beta-joey" : ""));
            add("pack-beta-peds", "Pedestrians", "beta-gta3d-peds beta-mafia beta-zaibatsu beta-diablos " +
                "beta-colombians loose-vehicle-68c5a492512f0fb647bf beta-override-fireman beta-pink-jacket beta-prerelease-fbi");
            add("pack-beta-animations", "Character Animations", "beta-sideways-hand beta-gang-sprint");
            add("pack-beta-vehicles", "Beta Vehicles", "pack-beta-vehicles pack-classic-wheels " +
                "loose-vehicle-8cb4826603cf7797e970 e3-red-dyablo rc-vehicle-antennas");
            add("pack-beta-finish", "Vehicle Finish", Collection.E3Paint +
                " beta-dark-glass beta-vehicle-lighting beta-gta3d-reflections");
            add("pack-beta-interface", "Interface Artwork", "e3-mission-portraits e3-weapon-icons beta-pager");
            add("pack-beta-radar", "Radar", "e3-orange-radar e3-gray-radar-rim loose-vehicle-b22785ceebca5a251b1f");
            add("pack-beta-audio", "Radio and Dialogue", "beta-radios-lite beta-police-radio" +
                (edition.IsBetaStory ? " beta-ps2-dialogue" : ""));
            add("pack-beta-sounds", "Sound Effects", "beta-teaser-sounds e3-effects");
            add("pack-beta-loading", "Loading Screens and Menus",
                edition.IsBetaStory ? "story-blue-loading e3-loading-hold" : "pack-e3-presentation");
            if (edition.IsBetaStory)
            {
                add("e3-logo", "E3 GTA III Logo", "e3-logo");
                add("pack-beta-story-cars", "Story Mission Revisions",
                    "beta-story-cars beta-campus-heights beta-love-butler beta-luigis-girls beta-marty");
            }

            // Keep individual live switch IDs. Show added mods and enabled overrides
            // even if the collection has grown since the preset was created.
            foreach (var group in mods.Where(m => !claimed.Contains(m.Id)).GroupBy(m => menuPack(m) ?? m.Id))
            {
                var first = group.First();
                if (!group.Any(m => selected.Contains(m.Id)) &&
                    ((first.Scope != edition.ContentPreset && first.Scope != edition.Name && first.Scope != "shared") ||
                     (edition.IsBetaStory && (group.Key == "iii-beta-demo" || group.Key == "pack-e3-presentation"))))
                    continue;
                packs.Add(new BetaPack { Id = group.Key, Name = DisplayName(first), Members = group.ToArray() });
            }
            return packs;
        }

        // First enable on an installation without a saved choice. Never enable
        // competing variants, an optional delay or extra vehicle effects together.
        static readonly HashSet<string> OptionalParts = new HashSet<string> {
#if INTEGRATED_BETA
            "beta-chinatown-green", "beta-chinatown-terraces",
#endif
            "beta-no-vegetation", "alpha-weather", "story-catalina-black", "beta-mafia",
            "loose-vehicle-b22785ceebca5a251b1f", "e3-red-dyablo", "beta-vehicle-lighting",
            "beta-gta3d-reflections", "e3-effects"
        };

        static IEnumerable<string> RestoreParts(string[] ids, HashSet<string> paused)
        {
            var restore = ids.Where(paused.Contains).ToArray();
            if (restore.Length != 0) return restore;
            var defaults = ids.Where(id => !OptionalParts.Contains(id)).ToArray();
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
                    // These two Story-only additions follow their shared switch
                    // even when Demo cannot discover the Story script files.
                    if (preview || edition.IsBetaStory) continue;
                    string extra = pack.Id == "pack-beta-cast" ? "beta-joey" :
                        pack.Id == "pack-beta-audio" ? "beta-ps2-dialogue" : null;
                    if (extra == null) continue;
                    if (enable && storyPaused.Remove(extra)) story.Add(extra);
                    if (!enable && story.Remove(extra)) storyPaused.Add(extra);
                }
                Collection.Resolve(edition, mods, selected);
            };
            if (preview) apply(PortableBeta.PausedParts(edition), null, null);
            else PortableBeta.Save(edition, selected, mods, apply, updated);
        }

        static List<BetaPack> BetaPacks(Edition edition, List<Mod> mods, Func<Mod, string> menuPack)
        {
            var packs = new List<BetaPack>();
            if (edition.ContentPreset != "GTA III Beta") return packs;
            var available = mods.Where(m => menuPack(m) == null && (m.Scope == edition.ContentPreset ||
                m.Scope == edition.Name || m.Scope == "shared")).ToDictionary(m => m.Id);
            Action<string, string, string> add = (id, name, members) =>
            {
                var parts = members.Split(' ').Where(available.ContainsKey).Select(key => available[key]).ToArray();
                if (parts.Length != 0)
                    packs.Add(new BetaPack { Id = "pack-beta-" + id, Name = name, Members = parts, Alternative = new Mod[0] });
            };
            add("finish", "Beta Vehicle Appearance", Collection.E3Paint + " beta-dark-glass beta-vehicle-lighting");
            add("lighting", "Beta Lighting", "e3-light-glows e3-lit-tiles beta-no-light-streaks");
            add("atmosphere", "Beta Atmosphere", "e3-weather e3-colour-filter");
            // This is a whole Story mission script, not campus map geometry.
            if (edition.IsBetaStory && available.ContainsKey("beta-story-cars") && available.ContainsKey(Heights))
                add("story-cars", "Beta Story Cars", "beta-story-cars " + Heights);
            add("railway", "Beta Railway", "e3-elevated-railway e3-silver-train");
            // Some Story installs still have Demo-only icons. Leave those
            // outside the group so switching portraits cannot request the mission.
            // Keep Basic Money Font and Beta HUD separate from each other and the icon pack.
            bool demoIcons = edition.IsBetaStory && available.ContainsKey("e3-weapon-icons") &&
                available["e3-weapon-icons"].Needs == "iii-beta-demo";
            add("interface", "Beta Interface", "e3-mission-portraits" + (demoIcons ? "" : " e3-weapon-icons"));
            add("ps2-audio", "Restored PS2 Audio", "beta-police-radio beta-ps2-dialogue");
            add("cast", "Beta Characters", Collection.BetaCast + " " + Collection.DonaldLove);

            const string officer = "loose-vehicle-68c5a492512f0fb647bf";
            const string blue = "loose-vehicle-b22785ceebca5a251b1f";
            const string orange = "e3-orange-radar";
            const string wingless = "loose-vehicle-8cb4826603cf7797e970";
            string gangs = "beta-mafia beta-zaibatsu beta-diablos beta-colombians " + officer;
            var early = gangs.Split(' ').Where(available.ContainsKey).Select(id => available[id]).ToArray();
            if (available.ContainsKey("beta-gta3d-peds") && early.Length != 0)
                packs.Add(new BetaPack {
                    Id = "pack-beta-peds", Name = "Beta Pedestrians (GTA 3D)",
                    Members = new[] { available["beta-gta3d-peds"] },
                    Other = "pack-beta-early-peds", OtherName = "Beta Pedestrians (Early)",
                    Alternative = early, Secondary = "pack-beta-early-peds"
                });
            else add("peds", "Beta Pedestrians", gangs + " beta-gta3d-peds");

            // These exact two IDs drive the native radar exclusion rule.
            if (available.ContainsKey(orange) && available.ContainsKey(blue))
                packs.Add(new BetaPack {
                    Id = orange, Name = "Beta Radar (Orange)", Members = new[] { available[orange] },
                    Other = blue, Secondary = blue, OtherName = "Beta Radar (E3 Blue)", Alternative = new[] { available[blue] },
                    Common = available.ContainsKey("e3-gray-radar-rim") ? "e3-gray-radar-rim" : null
                });
            if (available.ContainsKey("e3-red-dyablo") && available.ContainsKey(wingless))
                packs.Add(new BetaPack {
                    Id = "e3-red-dyablo", Name = "Dyablo (High Wing)", Members = new[] { available["e3-red-dyablo"] },
                    Other = wingless, Secondary = "e3-red-dyablo", OtherName = "Dyablo (E3)", Alternative = new[] { available[wingless] }
                });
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
            return id == "e3-fonts" || id == "e3-hud";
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
                if (preset.ContentPreset != "GTA III Beta") continue;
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
            var switches = mods.Where(m => linked ? owners.ContainsKey(m.Id) : !common.Contains(m.Id) &&
                (edition.ContentPreset != "GTA III Beta" || edition.IsBetaStory ||
                 m.Id != Heights || selected.Mods.Contains(m.Id))).GroupBy(key);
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
                    candidate.Mods.UnionWith(members.Where(id => !edition.IsBetaStory || id != "e3-startup"));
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
