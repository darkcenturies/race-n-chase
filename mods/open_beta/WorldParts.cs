using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Xml.Linq;

namespace GtaCollection
{
    static class WorldParts
    {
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

        internal const string Marker = "# world-parts-v1";
        internal static bool IsPart(Mod mod)
        {
            return mod.Id.StartsWith("world-", StringComparison.Ordinal) && mod.ComponentOf == NativeGta2000.Campaign;
        }

        internal static void RemoveLegacyOverlay(string root, Mod world, Dictionary<string, string> overlay)
        {
            var layout = ReleaseData.Read(root, "gta2000-world-parts.xml");
            if (layout == null)
                return;
            // An update extracted over an older installation can leave the old files in World.
            // Only the owning switch contributes those paths on the next launch.
            foreach (var file in layout.Elements("file"))
                overlay.Remove(((string)file.Attribute("target")).Replace('/', '\\'));
            foreach (var image in OriginalPayloads.For(OriginalPayloads.Read(root), world)
                         .Where(x => x.Attribute("worldImage") != null))
            {
                string key = MountPath((string)image.Attribute("path"), world).Replace('/', '\\');
                overlay.Remove(key);
                overlay.Remove(Path.ChangeExtension(key, ".dir"));
            }
        }

        static string MountPath(string path, Mod world)
        {
            if (path.StartsWith("files/", StringComparison.Ordinal))
                return path.Substring(6);
            if (path.StartsWith("foundation/", StringComparison.Ordinal))
                return "modloader/" + path.Substring(11);
            if (path.StartsWith("native/", StringComparison.Ordinal))
                return "modloader/" + world.NativeFolder + "/" + path.Substring(7);
            throw new InvalidDataException("Unknown world image location: " + path);
        }

        static void PrepareControllerArt(string scratch, string baseline, IEnumerable<XElement> files, Mod mod)
        {
            string root = Path.Combine(scratch, "collection-live", mod.Id);
            Directory.CreateDirectory(Path.Combine(root, "on"));
            Directory.CreateDirectory(Path.Combine(root, "off"));
            foreach (var group in files.GroupBy(e => Path.GetFileName((string)e.Attribute("target")),
                                                StringComparer.OrdinalIgnoreCase))
            {
                // Use the same search order as the campaign file resolver, then its asset mounts.
                var winner = group.OrderBy(e => {
                    string target = (string)e.Attribute("target");
                    return target.Contains("/" + Collection.ResourceBindings.Owner("base-provider") + "/shared/") ? 0 : target.Contains("/" + Collection.ResourceBindings.Owner("resource-provider") + "/") ? 1 : 2;
                }).First();
                string on = OriginalPayloads.Child(Path.GetDirectoryName(mod.AssetRoot), (string)winner.Attribute("source"));
                File.Copy(on, Path.Combine(root, "on", group.Key));
                string off = Path.Combine(baseline, "models", group.Key);
                if (File.Exists(off))
                    File.Copy(off, Path.Combine(root, "off", group.Key));
            }
        }

        static void PrepareSoundBanks(string scratch, string baseline, IEnumerable<XElement> files,
                                      Mod part, ICollection<FileStream> locks)
        {
            string root = Path.Combine(scratch, "collection-live", part.Id);
            Directory.CreateDirectory(root);
            foreach (var file in files)
            {
                string name = Path.GetFileName((string)file.Attribute("target"));
                if (name.Equals("vehsfx.dat", StringComparison.OrdinalIgnoreCase)) continue;
                string on = OriginalPayloads.Child(Path.GetDirectoryName(part.AssetRoot), (string)file.Attribute("source"));
                Collection.LinkOrCopy(on, Path.Combine(root, "on-" + name), locks);
                if (file.Attribute("original") != null)
                {
                    string off = OriginalPayloads.Child(baseline, (string)file.Attribute("original"));
                    Collection.LinkOrCopy(off, Path.Combine(root, "off-" + name), locks);
                }
            }
        }

        static bool PedTable(string name)
        {
            return name == "ped.dat" || name == "pedstats.dat" || name == "pedgrp.dat" || name == "fistfite.dat";
        }

        static void StageLiveFiles(string scratch, string baseline, IEnumerable<XElement> files, Mod part)
        {
            string root = Path.Combine(scratch, "collection-live", part.Id);
            Directory.CreateDirectory(root);
            foreach (var file in files)
            {
                string name = Path.GetFileName((string)file.Attribute("target")).ToLowerInvariant();
                string on = OriginalPayloads.Child(Path.GetDirectoryName(part.AssetRoot), (string)file.Attribute("source"));
                File.Copy(on, Path.Combine(root, "on-" + name));
                if (file.Attribute("original") != null)
                {
                    string off = OriginalPayloads.Child(baseline, (string)file.Attribute("original"));
                    File.Copy(off, Path.Combine(root, "off-" + name));
                }
            }
        }

        static void PrepareLiveTables(string scratch, string baseline, XElement layout, Dictionary<string, Mod> parts,
                                      IEnumerable<Mod> dropIns, ICollection<FileStream> locks)
        {
            foreach (var group in layout.Elements("file").GroupBy(e => (string)e.Attribute("mod")))
            {
                if (group.Key != Collection.ResourceBindings.Owner("world-particles") && group.Key != Collection.ResourceBindings.Owner("world-weather") && group.Key != Collection.ResourceBindings.Owner("early-weather") &&
                    group.Key != Collection.ResourceBindings.Owner("world-handling") && group.Key != Collection.ResourceBindings.Owner("world-controls") && group.Key != Collection.ResourceBindings.Owner("world-sounds") &&
                    group.Key != Collection.ResourceBindings.Owner("world-behaviour") && group.Key != Collection.ResourceBindings.Owner("world-language") && group.Key != Collection.ResourceBindings.Owner("world-weapons"))
                    continue;
                // Keep a player replacement above the bundled switch.
                var names = new HashSet<string>(group.Select(e => Path.GetFileName((string)e.Attribute("target"))),
                                                StringComparer.OrdinalIgnoreCase);
                if (group.Key == Collection.ResourceBindings.Owner("world-language") && names.Contains("english.gxt")) names.Add("american.gxt");
                if (dropIns.Any(m => m.DropInAssets.Keys.Any(k => names.Contains(Path.GetFileName(k)))))
                    continue;
                Mod part;
                if (!parts.TryGetValue(group.Key, out part) || group.Any(e => !File.Exists(OriginalPayloads.Child(
                        Path.GetDirectoryName(part.AssetRoot), (string)e.Attribute("source")))))
                    continue;
                if (group.Key == Collection.ResourceBindings.Owner("world-sounds"))
                {
                    PrepareSoundBanks(scratch, baseline, group, part, locks);
                    continue;
                }
                if (group.Key == Collection.ResourceBindings.Owner("world-controls"))
                {
                    PrepareControllerArt(scratch, baseline, group, part);
                    continue;
                }
                var liveFiles = group.AsEnumerable();
                if (group.Key == Collection.ResourceBindings.Owner("world-behaviour"))
                    liveFiles = liveFiles.Where(e => {
                        string name = Path.GetFileName((string)e.Attribute("target"));
                        return PedTable(name) || name == "ped.ifp";
                    });
                if (group.Key == Collection.ResourceBindings.Owner("world-weapons"))
                    liveFiles = liveFiles.Where(e => {
                        string target = (string)e.Attribute("target");
                        return target.EndsWith("/generic/weapons.dff", StringComparison.OrdinalIgnoreCase) ||
                            target.EndsWith("/world/data/weapon.dat", StringComparison.OrdinalIgnoreCase);
                    });
                StageLiveFiles(scratch, baseline, liveFiles, part);
            }
        }

        internal static void Stage(string root, string scratch, string baseline, Mod world, List<Mod> available,
                                   HashSet<string> active, Func<string, string> basePath,
                                   Dictionary<string, string> files, IEnumerable<Mod> dropIns, ICollection<FileStream> locks)
        {
            var layout = ReleaseData.Read(root, "gta2000-world-parts.xml");
            if (layout == null)
                return;
            var parts = available.ToDictionary(m => m.Id);
            var recipes =
                OriginalPayloads.For(OriginalPayloads.Read(root), world).Where(e => e.Attribute("worldImage") != null);
            string scope = Path.GetDirectoryName(Path.GetDirectoryName(world.AssetRoot));
            PrepareLiveTables(scratch, baseline, layout, parts, dropIns, locks);
            Mod materials;
            bool preloadMaterials = parts.TryGetValue(Collection.ResourceBindings.Owner("world-materials"), out materials) &&
                layout.Elements("file").Where(e => (string)e.Attribute("mod") == Collection.ResourceBindings.Owner("world-materials"))
                .All(e => File.Exists(OriginalPayloads.Child(Path.GetDirectoryName(materials.AssetRoot),
                    (string)e.Attribute("source"))));
            foreach (var e in layout.Elements("file"))
            {
                string key = (string)e.Attribute("mod");
                string target = OriginalPayloads.Child(scratch, (string)e.Attribute("target"));
                string src = null;
                // DX9 pipelines are attached once. Preload their material tables
                // in either state so changing the switch only changes rendering.
                if (active.Contains(key) || (preloadMaterials && key == Collection.ResourceBindings.Owner("world-materials")))
                {
                    src = OriginalPayloads.Child(Path.GetDirectoryName(parts[key].AssetRoot),
                                                 (string)e.Attribute("source"));
                    if (!File.Exists(src))
                        throw new FileNotFoundException("Missing enabled mod file", src);
                }
                else if (e.Attribute("original") != null)
                    src = OriginalPayloads.Child(baseline, (string)e.Attribute("original"));
                if (src == null)
                    continue;
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                // Scratch can contain hard links to original game data. Replace the link, never its contents.
                if (File.Exists(target))
                    File.Delete(target);
                File.Copy(src, target);
                files[((string)e.Attribute("target")).Replace('/', '\\')] = src;
            }
            foreach (var template in recipes)
            {
                var image = new XElement(template);
                var rows = image.Elements("entry").ToList();
                bool altered = rows.Any(r => !active.Contains((string)r.Attribute("switch")));
                foreach (var row in rows)
                {
                    string key = (string)row.Attribute("switch");
                    if (active.Contains(key) || row.Attribute("retailProp") != null)
                    {
                        row.SetAttributeValue("directory",
                                              Path.GetDirectoryName(parts[key].AssetRoot).Substring(scope.Length + 1).Replace('\\', '/') +
                                                  "/parts/" + (string)image.Attribute("assets"));
                        continue;
                    }
                    XElement original = row.Element("original");
                    if (original == null)
                    {
                        row.Remove();
                        continue;
                    }
                    foreach (var attr in original.Attributes())
                        row.SetAttributeValue(attr.Name, attr.Value);
                    row.SetAttributeValue("tail", null);
                }
                if (altered)
                {
                    int order = 0;
                    foreach (var row in image.Elements("entry").OrderBy(r => (int)r.Attribute("order")))
                        row.SetAttributeValue("order", order++);
                }
                string rel = (string)image.Attribute("path");
                string mount = MountPath(rel, world);
                string target = OriginalPayloads.Child(scratch, mount);
                string cache = Path.Combine(root, ".cache", "world-images");
                string built = altered ? target : OriginalPayloads.Child(cache, rel);
                // Detached inputs cannot be written through links in the play directory.
                if (altered)
                {
                    if (File.Exists(target))
                        File.Delete(target);
                    if (File.Exists(Path.ChangeExtension(target, ".dir")))
                        File.Delete(Path.ChangeExtension(target, ".dir"));
                }
                OriginalPayloads.Restore(root, Path.GetDirectoryName(world.AssetRoot), image, basePath, built, scope);
                files[mount.Replace('/', '\\')] = target;
                files[Path.ChangeExtension(mount, ".dir").Replace('/', '\\')] = Path.ChangeExtension(target, ".dir");
                if (!altered)
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    foreach (string ext in new[] { ".img", ".dir" })
                    {
                        string dst = Path.ChangeExtension(target, ext);
                        if (File.Exists(dst))
                            File.Delete(dst);
                        File.Copy(Path.ChangeExtension(built, ext), dst);
                    }
                }
            }
            Mod vehiclePart;
            if (parts.TryGetValue(Collection.ResourceBindings.Owner("world-vehicles"), out vehiclePart))
                WorldModelVariants.Stage(scratch, baseline, world, vehiclePart, active.Contains(Collection.ResourceBindings.Owner("world-vehicles")),
                                           layout, recipes, dropIns);
            Mod pedPart;
            if (parts.TryGetValue(Collection.ResourceBindings.Owner("world-people"), out pedPart))
                WorldModelVariants.StagePedestrians(scratch, baseline, pedPart, active.Contains(Collection.ResourceBindings.Owner("world-people")),
                                                     layout, recipes, dropIns);
            PrepareMap(scratch, baseline, world, active, layout.Element("props"), parts);
            // Drag-and-drop replacements resolve against every mounted archive, including
            // the retail car dictionary or city files prepared for this particular session.
            string retail = Path.Combine(scratch, "modloader", world.NativeFolder, "world", "retail");
            if (Directory.Exists(retail))
                foreach (string file in Directory.EnumerateFiles(retail, "*", SearchOption.AllDirectories))
                    files[file.Substring(scratch.Length + 1)] = file;
        }

        static List<string> Sections(IEnumerable<string> lines, bool cars, bool peds, bool rest)
        {
            var result = new List<string>();
            string section = "";
            foreach (string line in lines)
            {
                string s = line.Split('#') [0].Trim().ToLowerInvariant();
                if (s == "cars" || s == "peds")
                    section = s;
                if (section == "cars" ? cars : section == "peds" ? peds : rest)
                    result.Add(line);
                if (s == "end")
                    section = "";
            }
            return result;
        }

        static void AddRetailProps(string scratch, Mod world, XElement props, Mod mod, List<string> lines,
                                   System.Text.Encoding encoding)
        {
            string mount = "modloader/" + world.NativeFolder + "/world/retail/";
            var definitions = new List<string>();
            foreach (var group in props.Elements("definition").GroupBy(e => (string)e.Attribute("section")))
            {
                definitions.Add(group.Key);
                definitions.AddRange(group.Select(e => e.Value));
                definitions.Add("end");
            }
            File.WriteAllLines(Path.Combine(scratch, mount, "props.ide"), definitions, encoding);
            int before = lines.FindIndex(l => l.StartsWith("IPL ", StringComparison.OrdinalIgnoreCase));
            if (before < 0)
                before = lines.Count;
            lines.Insert(before++, "IDE " + mount + "props.ide");
            string collision = Path.Combine(Path.GetDirectoryName(mod.AssetRoot), "parts", "retail-props.col");
            if (File.Exists(collision))
            {
                File.Copy(collision, Path.Combine(scratch, mount, "props.col"));
                lines.Insert(before, "COLFILE 0 " + mount + "props.col");
            }
            var ids = props.Elements("model").ToDictionary(
                e => (string)e.Attribute("name"), e => (string)e.Attribute("id"), StringComparer.OrdinalIgnoreCase);
            foreach (string relative in Placements().Scenes)
            {
                string path = Path.Combine(scratch, relative);
                if (!File.Exists(path))
                    continue;
                var records = File.ReadAllLines(path, encoding);
                for (int i = 0; i < records.Length; ++i)
                {
                    var fields = records[i].Split(',');
                    string id;
                    if (fields.Length > 2 && ids.TryGetValue(fields[1].Trim(), out id))
                        records[i] = id + records[i].Substring(records[i].IndexOf(','));
                }
                File.Delete(path);
                File.WriteAllLines(path, records, encoding);
                lines.Add("IPL " + relative);
            }
        }

        static void PrepareMap(string scratch, string baseline, Mod world, HashSet<string> active, XElement props,
                               Dictionary<string, Mod> mods)
        {
            string folder = Path.Combine(scratch, "modloader", world.NativeFolder, "world", "data");
            string dat = Path.Combine(folder, "gta3.dat");
            var enc = System.Text.Encoding.GetEncoding(28591);
            var lines = File.ReadAllLines(dat, enc).ToList();
            bool stockCity = !active.Contains(Collection.ResourceBindings.Owner("world-city")), stockCars = !active.Contains(Collection.ResourceBindings.Owner("world-vehicles"));
            var placements = Placements();
            if (placements == null) throw new InvalidDataException("The selected map has no placement definition.");
            string authored = Path.Combine(scratch, placements.Ide);
            var authoredIde = File.ReadAllLines(authored, enc);
            var classicIde = File.ReadAllLines(Path.Combine(baseline, "data", "default.ide"), enc);
            if (stockCars || stockCity)
            {
                var ide = Sections(stockCity ? classicIde : authoredIde, false, false, true);
                ide.AddRange(Sections(stockCars ? classicIde : authoredIde, true, false, false));
                ide.AddRange(Sections(authoredIde, false, true, false));
                File.WriteAllLines(authored, ide, enc);
            }
            if (stockCity)
            {
                lines.RemoveAll(line => {
                    var s = line.Trim().Replace('\\', '/').ToLowerInvariant();
                    return s.StartsWith("ipl ") || s.StartsWith("mapzone ") ||
                           s.StartsWith("colfile ") && !s.Contains("weapon") ||
                           s.StartsWith("ide ") && !s.Contains("weapon") || s.Contains("shopping-pavement") ||
                           s.Contains("recovered-materials") || s.Contains("shared-world") ||
                           s.Contains("world/plant.");
                });
                // Retail cull lists contain entity indices baked for the retail insertion order and pool sizes.
                // This preset retains the campaign pools and selectable objects, just as on its authored map.
                File.WriteAllBytes(Path.Combine(folder, "cullzone.dat"), new byte[0]);
                var stockDat = new[] { "COLFILE 0 MODELS/COLL/WEAPONS.COL" }.Concat(
                    File.ReadAllLines(Path.Combine(baseline, "data", "gta3.dat"), enc));
                lines.Insert(0, "IDE " + placements.Ide);
                foreach (string line in stockDat)
                {
                    var fields = line.Trim().Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                    if (fields.Length < 2 ||
                        !new[] { "IDE", "IPL", "COLFILE", "MAPZONE", "TEXDICTION", "MODELFILE", "HIERFILE" }.Contains(
                            fields[0]))
                        continue;
                    string path = fields[fields.Length - 1].Replace('\\', '/');
                    string src = OriginalPayloads.Child(baseline, path);
                    string mounted = "modloader/" + world.NativeFolder + "/world/retail/" + path;
                    string dst = OriginalPayloads.Child(scratch, mounted);
                    Directory.CreateDirectory(Path.GetDirectoryName(dst));
                    File.Copy(src, dst, true);
                    fields[fields.Length - 1] = mounted;
                    lines.Add(String.Join(" ", fields));
                }
                // The original map needs retail scenery that isn't present in the compact campaign image.
                string full = Path.Combine(scratch, "models", "gta3.img");
                foreach (string ext in new[] { ".img", ".dir" })
                {
                    var target = Path.ChangeExtension(full, ext);
                    File.Delete(target);
                    File.Copy(Path.Combine(baseline, "models", "gta3" + ext), target);
                }
            }
            if (stockCars || stockCity)
            {
                string mount = "modloader/" + world.NativeFolder + "/world/retail/";
                string vehicleCol = Path.Combine(scratch, mount, "vehicles.col");
                Directory.CreateDirectory(Path.GetDirectoryName(vehicleCol));
                File.Copy(Path.Combine(baseline, "models", "coll", "vehicles.col"), vehicleCol, true);
                int insert = lines.FindIndex(l => l.StartsWith("IPL ", StringComparison.OrdinalIgnoreCase));
                if (insert < 0)
                    insert = lines.Count;
                lines.Insert(insert, "COLFILE 0 " + mount + "vehicles.col");
                if (!stockCars)
                {
                    lines.Insert(insert + 1, "COLFILE 0 " + mount + "mobile.col");
                }
                if (stockCars && !stockCity)
                {
                    var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                    foreach (var line in Sections(classicIde, true, false, false))
                    {
                        var columns = line.Split(',');
                        if (columns.Length < 3)
                            continue;
                        names.Add(columns[1].Trim() + ".dff");
                        if (columns[2].Trim() != "generic")
                            names.Add(columns[2].Trim() + ".txd");
                    }
                    using (var dir = new BinaryReader(File.OpenRead(Path.Combine(baseline, "models", "gta3.dir")))) using (
                        var img = File.OpenRead(Path.Combine(
                            baseline, "models",
                            "gta3.img"))) using (var retail =
                                                     File.Create(Path.Combine(
                                                         scratch, mount,
                                                         "classic.img"))) using (var index =
                                                                                     new BinaryWriter(File.Create(Path.Combine(
                                                                                         scratch, mount,
                                                                                         "classic.dir")))) while (dir
                                                                                                                      .BaseStream
                                                                                                                      .Position <
                                                                                                                  dir.BaseStream
                                                                                                                      .Length)
                    {
                        uint start = dir.ReadUInt32(), count = dir.ReadUInt32();
                        byte[] field = dir.ReadBytes(24);
                        string name = System.Text.Encoding.ASCII.GetString(field).Split((char)0)[0];
                        if (!names.Contains(name))
                            continue;
                        index.Write(checked((uint)(retail.Position / 2048)));
                        index.Write(count);
                        index.Write(field);
                        img.Position = (long)start * 2048;
                        using (var reader = new BinaryReader(img, System.Text.Encoding.ASCII, true))
                        {
                            int length = checked((int)count * 2048);
                            byte[] data = reader.ReadBytes(length);
                            if (data.Length != length)
                                throw new EndOfStreamException(name);
                            retail.Write(data, 0, length);
                        }
                    }
                    lines.Add("CDIMAGE " + mount + "classic.img");
                }
            }
            if (stockCity && props != null && mods.ContainsKey(placements.Provider))
                AddRetailProps(scratch, world, props, mods[placements.Provider], lines, enc);
            if (!active.Contains(Collection.ResourceBindings.Owner("world-weapons")))
                lines.RemoveAll(l => l.IndexOf("alpha-weapon", StringComparison.OrdinalIgnoreCase) >= 0);
            if (!active.Contains(Collection.ResourceBindings.Owner("world-people")))
                lines.RemoveAll(l => l.IndexOf("/peds.txd", StringComparison.OrdinalIgnoreCase) >= 0 &&
                                     !File.Exists(Path.Combine(scratch, l.Substring(l.IndexOf(' ') + 1))));
            lines.RemoveAll(line => {
                var tokens = line.Trim().Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                if (tokens.Length != 2 || (tokens[0] != "HIERFILE" && tokens[0] != "TEXDICTION"))
                    return false;
                string leaf = Path.GetFileName(tokens[1]);
                return ((stockCars && (leaf == "vehicles.dff" || leaf == "vehicles.txd")) ||
                        (!active.Contains(Collection.ResourceBindings.Owner("world-people")) && leaf == "peds.txd")) &&
                       !File.Exists(Path.Combine(scratch, tokens[1]));
            });
            File.WriteAllLines(dat, lines, enc);
        }
    }
}
