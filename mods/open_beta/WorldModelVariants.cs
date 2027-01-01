using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Xml.Linq;

namespace GtaCollection
{
    // Private next-spawn inputs. Keep the archive and IDE used at startup in place.
    static class WorldModelVariants
    {
        static string Part { get { return Collection.ResourceBindings.Owner("world-vehicles"); } }
        static string Txd { get { return "modloader/" + Collection.ResourceBindings.Owner("base-provider") + "/shared/models/vehicles.txd"; } }

        static Dictionary<int, string[]> ReadIde(string file, string section, int fieldsPerRow)
        {
            var rows = new Dictionary<int, string[]>();
            bool inside = false;
            foreach (string line in File.ReadLines(file, Encoding.GetEncoding(28591)))
            {
                string data = line.Split('#')[0].Trim();
                if (data == section) inside = true;
                if (data == "end") inside = false;
                string[] fields = data.Split(',').Select(s => s.Trim()).ToArray();
                int id;
                if (inside && fields.Length == fieldsPerRow && Int32.TryParse(fields[0], out id))
                    rows[id] = fields;
            }
            return rows;
        }

        static string ReadName(byte[] bytes, int offset, int length)
        {
            return Encoding.ASCII.GetString(bytes, offset, length).Split('\0')[0].Trim();
        }

        static IEnumerable<int> Chunks(byte[] data, int start, int end)
        {
            for (int pos = start; pos + 12 <= end;)
            {
                int size = BitConverter.ToInt32(data, pos + 4);
                if (size < 0 || size > end - pos - 12) yield break;
                yield return pos;
                pos += 12 + size;
            }
        }

        static int ChunkEnd(byte[] data, int pos) { return pos + 12 + BitConverter.ToInt32(data, pos + 4); }

        static Dictionary<string, byte[]> ReadClumps(string path)
        {
            var result = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            if (!File.Exists(path)) return result;
            byte[] data = File.ReadAllBytes(path);
            foreach (int start in Chunks(data, 0, data.Length))
            {
                if (BitConverter.ToUInt32(data, start) != 0x10) continue;
                int end = ChunkEnd(data, start);
                // The first extension of the frame-list chunk belongs to the root frame.
                int frames = Chunks(data, start + 12, end).FirstOrDefault(pos => BitConverter.ToUInt32(data, pos) == 0x0E);
                if (frames == 0) continue;
                int root = Chunks(data, frames + 12, ChunkEnd(data, frames))
                           .FirstOrDefault(pos => BitConverter.ToUInt32(data, pos) == 3);
                if (root == 0) continue;
                int node = Chunks(data, root + 12, ChunkEnd(data, root))
                           .FirstOrDefault(pos => BitConverter.ToUInt32(data, pos) == 0x0253F2FE);
                if (node == 0) continue;
                int length = BitConverter.ToInt32(data, node + 4);
                if (length <= 0 || length > 24) continue;
                string name = ReadName(data, node + 12, length);
                var clump = new byte[end - start];
                Buffer.BlockCopy(data, start, clump, 0, clump.Length);
                result[name] = clump;
            }
            return result;
        }

        static Dictionary<string, byte[]> ReadCollision(string path)
        {
            var result = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            if (!File.Exists(path)) return result;
            using (var stream = new BinaryReader(File.OpenRead(path)))
                while (stream.BaseStream.Position + 8 <= stream.BaseStream.Length)
                {
                    if (stream.ReadUInt32() != 0x4C4C4F43) break;
                    int length = stream.ReadInt32();
                    if (length < 64 || length > stream.BaseStream.Length - stream.BaseStream.Position) break;
                    byte[] data = stream.ReadBytes(length);
                    result[ReadName(data, 0, 24)] = data.Skip(24).ToArray();
                }
            return result;
        }

        static void ReadStockIndex(string baseline, Dictionary<string, XElement> entries)
        {
            using (var index = new BinaryReader(File.OpenRead(Path.Combine(baseline, "models", "gta3.dir"))))
                while (index.BaseStream.Position + 32 <= index.BaseStream.Length)
                {
                    long start = (long)index.ReadUInt32() * 2048;
                    int length = checked((int)index.ReadUInt32() * 2048);
                    string name = ReadName(index.ReadBytes(24), 0, 24);
                    entries[name] = new XElement("entry", new XAttribute("start", start), new XAttribute("length", length));
                }
        }

        static bool Extract(string file, string name, Dictionary<string, XElement> entries, string parts,
                            string baseline, Dictionary<string, byte[]> clumps)
        {
            XElement entry;
            byte[] clump;
            if (clumps != null && clumps.TryGetValue(Path.GetFileNameWithoutExtension(name), out clump))
            {
                File.WriteAllBytes(file, clump);
                return true;
            }
            if (!entries.TryGetValue(name, out entry)) return false;
            string local = Path.Combine(parts, (string)entry.Attribute("directory") ?? "", name);
            if (entry.Attribute("directory") != null && File.Exists(local))
            {
                File.Copy(local, file, true);
                return true;
            }
            if (entry.Attribute("start") == null) return false;
            string relative = (string)entry.Attribute("source") ?? "models/gta3.img";
            using (var stream = new BinaryReader(File.OpenRead(OriginalPayloads.Child(baseline, relative))))
            {
                stream.BaseStream.Position = (long)entry.Attribute("start");
                int length = (int)entry.Attribute("length");
                byte[] data = stream.ReadBytes(length);
                if (data.Length != length) return false;
                File.WriteAllBytes(file, data);
            }
            return true;
        }

        static Dictionary<string, XElement> ReadVariantIndex(string baseline, string folder, bool useStock,
                                                               IEnumerable<XElement> recipes, string owner)
        {
            var entries = new Dictionary<string, XElement>(StringComparer.OrdinalIgnoreCase);
            if (useStock)
                ReadStockIndex(baseline, entries);
            else
                foreach (var image in recipes.Reverse())
                    foreach (var row in image.Elements("entry").Where(r => (string)r.Attribute("switch") == owner))
                    {
                        var e = new XElement(row);
                        e.SetAttributeValue("directory", "parts/" + (string)image.Attribute("assets"));
                        string name = (string)row.Attribute("name");
                        if (File.Exists(Path.Combine(folder, (string)e.Attribute("directory"), name)) || e.Attribute("start") != null)
                            entries[name] = e;
                    }
            return entries;
        }

        static string AuthoredIde(string scratch)
        {
            var placements = NativeGta2000.Placements();
            return placements == null ? null : Path.Combine(scratch, placements.Ide);
        }

        static string[] Names(string[] row) { return new[] { row[1] + ".dff", row[2] + ".txd" }; }

        static HashSet<string> Overridden(IEnumerable<Mod> dropIns)
        {
            return new HashSet<string>(dropIns.SelectMany(m => m.DropInAssets.Keys)
                .Select(Path.GetFileName), StringComparer.OrdinalIgnoreCase);
        }

        internal static void StagePedestrians(string scratch, string baseline, Mod part, bool enabled,
                                              XElement layout, IEnumerable<XElement> recipes, IEnumerable<Mod> dropIns)
        {
            string owner = Collection.ResourceBindings.Owner("world-people");
            string authoredIde = AuthoredIde(scratch);
            if (!File.Exists(authoredIde)) return;
            var authored = ReadIde(authoredIde, "peds", 7);
            var stock = ReadIde(Path.Combine(baseline, "data", "default.ide"), "peds", 7);
            string folder = Path.GetDirectoryName(part.AssetRoot);
            var index = ReadVariantIndex(baseline, folder, enabled, recipes, owner);
            var overridden = Overridden(dropIns);
            var dictionary = layout.Elements("file").FirstOrDefault(e => (string)e.Attribute("mod") == owner &&
                Path.GetFileName((string)e.Attribute("target")).Equals("peds.txd", StringComparison.OrdinalIgnoreCase));
            string generic = enabled ? Path.Combine(baseline, "models", "generic.txd") :
                dictionary == null ? "" : Path.Combine(folder, (string)dictionary.Attribute("source"));
            string root = Path.Combine(scratch, "collection-live", owner);
            Directory.CreateDirectory(root);
            if (File.Exists(generic) && !overridden.Contains("peds.txd") && !overridden.Contains("generic.txd"))
                File.Copy(generic, Path.Combine(root, "shared.txd"));
            using (var table = new StreamWriter(Path.Combine(root, "peds.txt"), false, Encoding.ASCII))
                foreach (var pair in (enabled ? stock : authored))
                {
                    int id = pair.Key;
                    string[] variant = pair.Value, original;
                    if (id == 0 || !(enabled ? authored : stock).TryGetValue(id, out original)) continue;
                    // The running campaign owns the roster, voice/AI and animation hierarchy.
                    // Only pair slots with matching pedestrian role and animation group.
                    if (variant[3] != original[3] || variant[5] != original[5]) continue;
                    string[] names = Names(variant);
                    if (names.Concat(Names(original)).Any(overridden.Contains)) continue;
                    string stem = Path.Combine(root, id.ToString());
                    bool shared = variant[2] == "generic";
                    if (!Extract(stem + ".dff", names[0], index, folder, baseline, null)) continue;
                    if (shared ? !File.Exists(Path.Combine(root, "shared.txd")) :
                        !Extract(stem + ".txd", names[1], index, folder, baseline, null)) continue;
                    table.WriteLine(id + " " + (shared ? "1" : "0"));
                }
        }

        internal static void Stage(string scratch, string baseline, Mod world, Mod part, bool enabled,
                                   XElement layout, IEnumerable<XElement> recipes, IEnumerable<Mod> dropIns)
        {
            string authoredIde = AuthoredIde(scratch);
            if (!File.Exists(authoredIde)) return;
            var authored = ReadIde(authoredIde, "cars", 12);
            var stock = ReadIde(Path.Combine(baseline, "data", "default.ide"), "cars", 12);
            string mods = Path.GetDirectoryName(part.AssetRoot);
            var files = layout.Elements("file").Where(f => (string)f.Attribute("mod") == Part)
                              .ToDictionary(f => (string)f.Attribute("target"), f => (string)f.Attribute("source"));
            string generic = Path.Combine(mods, files[Txd]);
            if (!enabled && !File.Exists(generic)) return;
            string core = "modloader/" + world.NativeFolder + "/shared/models/generic/";
            var clumps = enabled ? null : ReadClumps(Path.Combine(mods, files[core + "vehicles.dff"]));
            var bounds = enabled ? ReadCollision(Path.Combine(baseline, "models", "coll", "vehicles.col")) :
                ReadCollision(Path.Combine(mods, files["modloader/" + world.NativeFolder + "/world/retail/mobile.col"]));
            var variantFiles = ReadVariantIndex(baseline, mods, enabled, recipes, Part);
            var overridden = Overridden(dropIns);
            string root = Path.Combine(scratch, "collection-live", Part);
            Directory.CreateDirectory(root);
            if (!enabled) File.Copy(generic, Path.Combine(root, "shared.txd"));
            using (var table = new StreamWriter(Path.Combine(root, "vehicles.txt"), false, Encoding.ASCII))
                foreach (var pair in (enabled ? stock : authored))
                {
                    int id = pair.Key;
                    string[] variant = pair.Value, original;
                    if (!(enabled ? authored : stock).TryGetValue(id, out original) || variant[3] != original[3])
                        continue;
                    string[] names = {variant[1] + ".dff", variant[2] + ".txd", original[1] + ".dff", original[2] + ".txd"};
                    if (names.Any(overridden.Contains)) continue;
                    string stem = Path.Combine(root, id.ToString());
                    if (!Extract(stem + ".dff", names[0], variantFiles, mods, baseline, clumps))
                        continue;
                    bool genericTxd = !enabled && variant[2] == "generic";
                    if (!genericTxd && !Extract(stem + ".txd", names[1], variantFiles, mods, baseline, null))
                        continue;
                    byte[] collision;
                    if (bounds.TryGetValue(variant[1], out collision))
                        File.WriteAllBytes(stem + ".col", collision);
                    table.WriteLine(id + " " + variant[5] + " " + variant[10] + " " + variant[11] + " " + variant[9] + " " + (genericTxd ? "1" : "0"));
                }
        }
    }
}
