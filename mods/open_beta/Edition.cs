using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace GtaCollection
{
    sealed partial class Edition
    {
        internal readonly string Name, Engine, DefaultMod, ContentPreset, Role;

        internal Edition(string name, string engine, string defaultMod, string preset = null, string role = "")
        {
            Name = name;
            Engine = engine;
            DefaultMod = defaultMod;
            ContentPreset = preset ?? name;
            Role = role;
        }

        internal bool LinkedProfile { get { return Collection.ResourceBindings.SessionRole("linked", this); } }
        internal bool IsBetaStory { get { return Collection.ResourceBindings.SessionRole("story", this); } }
        internal bool IsClean { get { return DefaultMod == null; } }
        public override string ToString() { return Name; }
    }

    public static partial class Collection
    {
        // Permissions come from the installed profile table, never from a mod's XML.
        static class NativePolicy
        {
            static readonly string[][] Rows = ModTable("resources")
                .Where(r => r[0].StartsWith("native-", StringComparison.Ordinal)).ToArray();

            internal static bool Isolated(string scope)
            {
                return Rows.Any(r => r.Length == 2 && r[0] == "native-isolated" && r[1] == scope);
            }

            internal static IEnumerable<string> ReservedDirectories()
            {
                return Rows.Where(r => r.Length == 2 && r[0] == "native-reserved" &&
                    r[1].Length > 0 && r[1].IndexOfAny(Path.GetInvalidFileNameChars()) < 0)
                    .Select(r => r[1]);
            }

            internal static bool Hidden(Edition edition, string id)
            {
                return Rows.Any(r => r.Length == 3 && r[0] == "native-hide" &&
                    r[1] == edition.ContentPreset && r[2] == id);
            }

            internal static bool Allowed(Edition edition, Edition owner, string scope, string[] engines,
                                         string id, string feature, string variant)
            {
                if (Rows.Any(r => r.Length == 3 && r[0] == "native-scope" &&
                    r[1] == id && r[2] != scope)) return false;
                if (feature.Length == 0) return true;
                if (!ValidId(feature) || engines.Any(String.IsNullOrEmpty) ||
                    engines.Distinct().Count() != engines.Length) return false;
                foreach (var row in Rows)
                {
                    if (row.Length != 6 || row[0] != "native-feature" || row[1] != scope ||
                        row[3] != id || row[4] != feature || engines.Except(row[2].Split(' ')).Any()) continue;
                    switch (row[5])
                    {
                    case "switch": return true;
                    case "local": return edition.Name == scope && id == feature;
                    case "campaign": return owner != null && owner.Engine == edition.Engine &&
                        owner.DefaultMod == id && id == feature && variant.Length != 0;
                    default: return false;
                    }
                }
                return false;
            }
        }

        // Preserve registration order for menu badges, working directories and saved priorities.
        // Defer table I/O until the host has initialized its root and identifier checks.
        static class Catalog
        {
            internal static readonly Edition[] Profiles, Clean;

            static Catalog()
            {
                var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "shared" };
                var profiles = new List<Edition>();
                var clean = new List<Edition>();
                foreach (var r in ModTable("launcher").Where(row => row[0] == "edition"))
                {
                    if (r.Length != 7 || !Regex.IsMatch(r[1], @"\A[A-Za-z0-9][A-Za-z0-9 _'-]{0,62}[A-Za-z0-9]\z") ||
                        Regex.IsMatch(r[1], @"\A(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])\z", RegexOptions.IgnoreCase) ||
                        !names.Add(r[1]) || (r[2] != "re3" && r[2] != "reVC") ||
                        (r[3] != "clean" && r[3] != "modpack" && r[3] != "profile") ||
                        (r[3] == "modpack" ? !ValidId(r[4]) : r[4] != "-") ||
                        (r[6] != "-" && !ValidId(r[6])))
                        throw new InvalidDataException("Invalid or duplicate profile in launcher.tsv");
                    var item = new Edition(r[1], r[2], r[4] == "-" ? null : r[4],
                                           r[5] == "-" ? null : r[5], r[6] == "-" ? "" : r[6]);
                    if (r[3] == "clean") clean.Add(item);
                    else profiles.Add(item);
                }
                if (profiles.Count + clean.Count == 0 || profiles.Count > 31 ||
                    profiles.Count(NativeGta2000.IsEdition) > 1 ||
                    profiles.Any(e => NativeGta2000.IsEdition(e) && (e.IsClean || e.Engine != "re3")) ||
                    clean.Any(NativeGta2000.IsEdition) ||
                    clean.GroupBy(e => e.Engine).Any(g => g.Count() != 1) ||
                    clean.Any(e => e.ContentPreset != e.Name) ||
                    profiles.Any(e => !profiles.Any(target => target.Name == e.ContentPreset &&
                        target.Engine == e.Engine && target.ContentPreset == target.Name)))
                    throw new InvalidDataException("Missing or inconsistent profile catalog in launcher.tsv");
                Profiles = profiles.ToArray();
                Clean = clean.ToArray();
            }
        }

        internal static Edition[] Editions { get { return Catalog.Profiles; } }
        internal static Edition[] CleanEditions { get { return Catalog.Clean; } }
    }
}
