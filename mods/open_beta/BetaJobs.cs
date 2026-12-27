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
        internal static bool Composed(string id)
        {
            return StoryOnly(id) || id == "beta-pager";
        }

        internal static bool StoryOnly(string id)
        {
            return id == "beta-joey" || id == "beta-marty" || id == "beta-paramedic";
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
            var omitted = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
                "gang01.dff", "gang01.txd", "gang02.dff", "gang02.txd"
            };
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

        // S0_MAS resolves its animation track by model name. Keep JOEY2
        // registered and change only the two streamed assets behind it.
        internal static void StageJoey(string scratch, Mod mod, List<Mod> dropIns)
        {
            string folder = Path.Combine(scratch, @"collection-live\beta-joey");
            Directory.CreateDirectory(folder);
            ArchiveReuse.ExtractActor(Path.Combine(scratch, @"models\gta3.img"), folder, "joey", "joey2");
            var pair = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var name in new[] { "joey2.dff", "joey2.txd" })
                pair.Add(name, Path.Combine(folder, name));
            dropIns.Add(new Mod { Id = mod.Id, Name = mod.Name, Priority = mod.Priority, DropInAssets = pair });
        }

        internal static void StageScript(string scratch, IEnumerable<Mod> enabled)
        {
            foreach (var mod in enabled.Where(m => m.Id == "beta-marty" || m.Id == "beta-paramedic"))
            {
                var folder = Path.Combine(mod.AssetRoot, "collection-live", mod.Id);
                Apply(Path.Combine(scratch, @"data\main.scm"), folder, mod.Id);
                if (mod.Id == "beta-paramedic")
                {
                    string strings = Path.Combine(folder, "dispatch.gxt");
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
            string text = Path.Combine(assets, @"TEXT\american.gxt");
            foreach (string file in Directory.GetFiles(Path.Combine(scratch, "TEXT"), "*.gxt"))
                Compose(file, tmp => FrontendText.MergeRetailStory(file, text, tmp, "E3PASS"));
        }

        internal static void StageHud(string scratch, IEnumerable<Mod> enabled)
        {
            string hud = Path.Combine(scratch, @"models\hud.txd");
            foreach (var mod in enabled.Where(m => m.Id == "beta-pager" || m.Id == "beta-marty"))
            {
                string art = Path.Combine(mod.AssetRoot, "collection-live", mod.Id, "art.txd");
                Compose(hud, tmp => BetaWeaponIcons.Merge(hud, art, tmp));
                if (mod.Id == "beta-pager")
                {
                    string fonts = Path.Combine(scratch, @"models\fonts.txd");
                    if (File.Exists(fonts)) Compose(fonts, tmp => BetaWeaponIcons.PagerMask(fonts, tmp));
                }
            }
        }
    }
}
