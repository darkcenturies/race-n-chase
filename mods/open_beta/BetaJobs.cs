using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Security.Cryptography;
using System.Xml.Linq;

namespace GtaCollection
{
    static class BetaJobs
    {
        static readonly string[][] Rules = Collection.ModTable("scripts").ToArray();
        static string[] Rule(string action, string id, int fields)
        {
            if (String.IsNullOrEmpty(id)) return null;
            return Rules.FirstOrDefault(r => r.Length == fields && r[0] == action &&
                Collection.ResourceBindings.Owner(r[1]) == id);
        }

        static bool Asset(string file, string extension)
        {
            return file.EndsWith(extension, StringComparison.OrdinalIgnoreCase) &&
                Collection.Outfits.Stem(Path.GetFileNameWithoutExtension(file)) &&
                Path.GetFileName(file) == file;
        }

        internal static bool Composed(string id)
        {
            return StoryOnly(id) || Rule("hud", id, 4) != null;
        }

        internal static bool StoryOnly(string id)
        {
            return Rule("actor", id, 4) != null || Rule("patch", id, 3) != null;
        }

        internal static bool Reserved(string id, string path)
        {
            return Rules.Any(r => r.Length == 3 && r[0] == "reserve" &&
                Collection.ResourceBindings.Owner(r[1]) == id && r[2].Length > 0 &&
                path.StartsWith(r[2].Replace('/', '\\'), StringComparison.OrdinalIgnoreCase));
        }

        internal static bool PedIndex(string id, string path)
        {
            return Rules.Any(r => r.Length == 3 && r[0] == "ped-index" && id == r[1] &&
                Asset(r[2], ".dir") && String.Equals(path, Path.Combine("models",r[2]), StringComparison.OrdinalIgnoreCase));
        }

        // Session files can be hard links to original data. Always replace the
        // directory entry after composing the entire result in a private file.
        static void Compose(string path, Action<string> write)
        {
            string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                write(temp);
                Collection.MoveToSession(temp, path);
            }
            finally { if (File.Exists(temp)) File.Delete(temp); }
        }

        static void Apply(string path, string folder, string id)
        {
            var script = File.ReadAllBytes(path);
            using (var hash = SHA256.Create())
            {
                Action<int,byte[],string> apply = (start, data, expected) => {
                    if (start < 0 || data.Length == 0 || start > script.Length - data.Length ||
                        !String.Equals(BitConverter.ToString(hash.ComputeHash(script, start, data.Length)).Replace("-", ""),
                                       expected, StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException(id + " is incompatible with the selected main.scm. Disable it or use the III Beta Story script.");
                    Buffer.BlockCopy(data, 0, script, start, data.Length);
                };
                string binary = Path.Combine(folder, "story.scmpatch");
                if (File.Exists(binary))
                {
                    using (var input = new BinaryReader(File.OpenRead(binary)))
                    {
                        if (input.ReadUInt32() != 0x314D4353 || input.BaseStream.Length <= 4)
                            throw new InvalidDataException("Invalid SCM patch: " + id);
                        while (input.BaseStream.Position < input.BaseStream.Length)
                        {
                            int start = input.ReadInt32(), size = input.ReadInt32();
                            if (size <= 0 || size > script.Length || size > input.BaseStream.Length - input.BaseStream.Position - 32)
                                throw new InvalidDataException("Invalid SCM patch block: " + id);
                            string expected = BitConverter.ToString(input.ReadBytes(32)).Replace("-", "");
                            apply(start, input.ReadBytes(size), expected);
                        }
                    }
                }
                else // Editable source and older Collection layouts.
                    foreach (var block in XElement.Load(Path.Combine(folder, "story.xml")).Elements("block"))
                        apply((int)block.Attribute("offset"), Convert.FromBase64String(block.Value), (string)block.Attribute("sha256"));
            }
            Compose(path, tmp => File.WriteAllBytes(tmp, script));
        }

        // The separate GTA 3D Peds archive otherwise shadows both final
        // Mafia slots, even with Early Mafia disabled. Keep its IMG intact.
        internal static void StagePedIndex(string original, string target)
        {
            var omitted = new HashSet<string>(Rules.Where(r => r.Length == 2 && r[0] == "omit-ped" &&
                Collection.Outfits.Stem(r[1])).SelectMany(r => new[] { r[1] + ".dff", r[1] + ".txd" }),
                StringComparer.OrdinalIgnoreCase);
            byte[] data = File.ReadAllBytes(original);
            if (data.Length % 32 != 0) throw new InvalidDataException("Incomplete GTA 3D Peds directory.");
            using (var filtered = new MemoryStream())
            {
                for (int i = 0; i < data.Length; i += 32)
                    if (!omitted.Contains(Encoding.ASCII.GetString(data, i + 8, 24).Split('\0')[0]))
                        filtered.Write(data, i, 32);
                string temp = target + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try
                {
                    File.WriteAllBytes(temp, filtered.ToArray());
                    Collection.MoveToSession(temp, target);
                }
                finally { if (File.Exists(temp)) File.Delete(temp); }
            }
        }

        // Preserve the registered animation slot while replacing its model and texture pair.
        internal static void StageActors(string scratch, IEnumerable<Mod> enabled, List<Mod> dropIns)
        {
            foreach (var mod in enabled)
            {
                var rule = Rule("actor", mod.Id, 4);
                if (rule == null || !Collection.Outfits.Stem(rule[2]) || !Collection.Outfits.Stem(rule[3])) continue;
                string folder = Path.Combine(scratch, "collection-live", mod.Id);
                Directory.CreateDirectory(folder);
                ArchiveReuse.ExtractActor(Path.Combine(scratch, @"models\gta3.img"), folder, rule[2], rule[3]);
                var pair = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                foreach (var name in new[] { rule[3] + ".dff", rule[3] + ".txd" })
                    pair.Add(name, Path.Combine(folder, name));
                dropIns.Add(new Mod { Id = mod.Id, Name = mod.Name, Priority = mod.Priority, DropInAssets = pair });
            }
        }

        internal static void StageScript(string scratch, IEnumerable<Mod> enabled)
        {
            foreach (var mod in enabled)
            {
                var rule = Rule("patch", mod.Id, 3);
                if (rule == null) continue;
                var folder = Path.Combine(mod.AssetRoot, "collection-live", mod.Id);
                Apply(Path.Combine(scratch, @"data\main.scm"), folder, mod.Id);
                if (Asset(rule[2], ".gxt"))
                {
                    string strings = Path.Combine(folder, rule[2]);
                    foreach (var file in Directory.GetFiles(Path.Combine(scratch, "TEXT"), "*.gxt"))
                        Compose(file, tmp => FrontendText.MergeRetailStory(file, strings, tmp));
                }
            }
        }

        // Compose Story first. Its fixed-offset edits must never run on the
        // short mission. Keep every other overlay, including the PS2 dialogue.
        internal static void StageDelivery(string scratch, string assets)
        {
            string source = Path.Combine(assets, @"data\main.scm");
            byte[] data = File.ReadAllBytes(source);
            using (var hash = SHA256.Create())
                if (BitConverter.ToString(hash.ComputeHash(data)).Replace("-", "") !=
                    "7C825C8D8ACAD616905F48CE97EF50BBA5B39F11DAB08E0458D484B250ADB544")
                    throw new InvalidDataException("Unexpected delivery mission script.");
            Compose(Path.Combine(scratch, @"data\main.scm"), tmp => File.WriteAllBytes(tmp, data));
            var rule = Rules.FirstOrDefault(r => r.Length == 3 && r[0] == "delivery-text" &&
                Asset(r[1], ".gxt") && Collection.Outfits.Stem(r[2]) && r[2].Length <= 8);
            if (rule == null) return;
            string text = Path.Combine(assets, "TEXT", rule[1]);
            foreach (string file in Directory.GetFiles(Path.Combine(scratch, "TEXT"), "*.gxt"))
                Compose(file, tmp => FrontendText.MergeRetailStory(file, text, tmp, rule[2]));
        }

        internal static void StageHud(string scratch, IEnumerable<Mod> enabled)
        {
            string hud = Path.Combine(scratch, @"models\hud.txd");
            foreach (var mod in enabled)
            {
                var rule = Rule("hud", mod.Id, 4);
                if (rule == null || !Asset(rule[2], ".txd")) continue;
                string art = Path.Combine(mod.AssetRoot, "collection-live", mod.Id, rule[2]);
                Compose(hud, tmp => BetaWeaponIcons.Merge(hud, art, tmp));
                if (rule[3] == "mask")
                {
                    string fonts = Path.Combine(scratch, @"models\fonts.txd");
                    if (File.Exists(fonts)) Compose(fonts, tmp => BetaWeaponIcons.PagerMask(fonts, tmp));
                }
            }
        }
    }
}
