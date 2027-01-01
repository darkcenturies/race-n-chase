using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace GtaCollection
{
    static class DropInMods
    {
        static readonly StringComparer Paths = StringComparer.OrdinalIgnoreCase;
        static readonly HashSet<string> AssetExtensions = new HashSet<string>(
            ".dff .txd .ifp .col .ide .ipl .dat .cfg .zon .scm .img .dir .gxt .wav .mp3 .ogg .adf .raw .sdt .bmp .png .tga .mpg .bik .anm .fit".Split(' '), Paths);
        static readonly HashSet<string> StreamExtensions = new HashSet<string>(
            ".dff .txd .ifp .col .ipl".Split(' '), Paths);
        static readonly HashSet<string> RasterExtensions = new HashSet<string>(
            ".bmp .png .tga".Split(' '), Paths);
        static readonly HashSet<string> WorldLists = new HashSet<string>(
            "gta3.dat gta_vc.dat gta_forever.dat default.dat".Split(' '), Paths);
        static readonly HashSet<string> GameFolders = new HashSet<string>(
            "anim audio data flight-cabin models movies skins text txd textures neo".Split(' '), Paths);
        // These loose dictionaries are loaded by the reVC std.fx plugin.
        static readonly HashSet<string> ViceTexturePaths = new HashSet<string>(
            "hud.txd particle.txd fronten1.txd fronten2.txd fonts.txd fonts_p.txd fonts_r.txd fonts_j.txd"
                .Split(' ').Select(name => Path.Combine("models", name)), Paths);
        static string Campaign { get {
            string folder = Collection.ResourceBindings.Owner("base-provider");
            if (folder.Length == 0) throw new InvalidDataException("Missing campaign archive provider.");
            return Path.Combine("modloader", folder);
        } }
        static string CampaignWorld { get { return Campaign + @"\world"; } }
        static string CampaignShared { get { return Campaign + @"\shared"; } }
        static string Gta3d { get { return CampaignShared + @"\models\gta3d.img"; } }
        const string StockImage = @"models\gta3.img";
        static readonly string[] MapOrder = { "IDE", "COLFILE", "MAPZONE", "IPL" };

        internal static bool IsAsset(string path)
        {
            string extension = Path.GetExtension(path);
            return AssetExtensions.Contains(extension) && (!RasterExtensions.Contains(extension) || GameRelative(path) != null) &&
                !Paths.Equals(Path.GetFileName(path), "txd.img") && !Paths.Equals(Path.GetFileName(path), "txd.dir");
        }

        internal static bool ChangesWorld(string path)
        {
            return Paths.Equals(Path.GetExtension(path), ".scm") || Paths.Equals(Path.GetExtension(path), ".ipl") ||
                Paths.Equals(Path.GetExtension(path), ".ide") || WorldLists.Contains(Path.GetFileName(path));
        }

        internal static string SaveSuffix(List<Mod> mods)
        {
            string key = string.Join("\n", mods.Where(mod => mod.DropInAssets.Keys.Any(ChangesWorld))
                .Select(mod => mod.Id).OrderBy(id => id, StringComparer.Ordinal));
            if (key.Length == 0) return "";
            using (var hash = SHA256.Create())
                return "-mods-" + BitConverter.ToString(hash.ComputeHash(Encoding.UTF8.GetBytes(key)), 0, 6)
                    .Replace("-", "").ToLowerInvariant();
        }

        internal static void Apply(string root, Edition edition, bool gta2000, bool forever,
                                   IEnumerable<string> staged, List<Mod> mods, Dictionary<string, Mod> owners,
                                   HashSet<string> detachedImages, BetaMount mount, List<FileStream> handles)
        {
            var paths = new HashSet<string>(staged, Paths);
            var direct = new Dictionary<string, string>(Paths);
            var collisionOverlays = new Dictionary<string, List<string>>(Paths);
            var textureOverlays = new Dictionary<string, List<string>>(Paths);
            var streamedOverlays = new Dictionary<string, Dictionary<string, List<string>>>(Paths);
            var nativeTextures = new Dictionary<string, string>(Paths);
            var streams = new Dictionary<string, Dictionary<string, string>>(Paths);
            string dat = gta2000 ? CampaignWorld + @"\data\gta3.dat" :
                forever ? @"data\gta_forever.dat" : edition.Engine == "reVC" ? @"data\gta_vc.dat" : @"data\gta3.dat";
            var mounts = ReadMounts(root, gta2000);
            var lists = new[] { Path.Combine(root, @"data\default.dat"), Path.Combine(root, dat) };
            var registered = lists.SelectMany(file => ReadDatPaths(file,
                "IDE", "IPL", "COLFILE", "TEXDICTION", "MODELFILE", "HIERFILE", "MAPZONE")).ToList();
            // Resolve loose names once per priority group. Looking through the
            // entire base game for each streamed model scales quadratically.
            var byName = paths.ToLookup(path => Path.GetFileName(path), Paths);
            var registeredByName = registered.Where(paths.Contains).ToLookup(path => Path.GetFileName(path), Paths);
            // Both streaming loaders read the mounted archives from last to first.
            var imageOrder = new[] { StockImage }.Concat(gta2000 ? new[] { Gta3d } : new string[0])
                .Concat(lists.SelectMany(file => ReadDatPaths(file, "CDIMAGE"))).Reverse().Distinct(Paths).ToList();
            var images = new Dictionary<string, HashSet<string>>(Paths);
            bool needsStreamLookup = mods.Any(mod => mod.DropInAssets.Keys.Any(path =>
                StreamExtensions.Contains(Path.GetExtension(path))));
            if (needsStreamLookup)
                foreach (string image in imageOrder.Where(path => paths.Contains(path) &&
                    paths.Contains(Path.ChangeExtension(path, ".dir"))))
                    images.Add(image, ArchiveReuse.MemberNames(Path.Combine(root, image)));

            if (mount != null && images.ContainsKey(StockImage))
                images[StockImage].UnionWith(mount.Streams.Keys);
            var datExtras = new List<string>();
            // A preferred provider must be active and own the exact file.
            var preferred = Collection.Outfits.Rows.Where(r => r.Length == 4 && r[0] == "prefer" &&
                mods.Any(m => m.Id == r[1] && m.DropInAssets.ContainsKey(r[3]))).ToArray();
            foreach (Mod mod in mods)
            {
                Collection.ValidateImagePairs(mod, mod.DropInAssets);
                bool addsDefinitions = mod.DropInAssets.Keys.Any(path => Paths.Equals(Path.GetExtension(path), ".ide"));
                foreach (var asset in mod.DropInAssets)
                {
                    if (preferred.Any(r => mod.Id == r[2] && Paths.Equals(asset.Key, r[3])))
                        continue;
                    string name = Path.GetFileName(asset.Key);
                    string extension = Path.GetExtension(name);
                    string relative = GameRelative(asset.Key);
                    string namedImage = asset.Key.Split('\\').Reverse().Skip(1)
                        .FirstOrDefault(part => Paths.Equals(Path.GetExtension(part), ".img"));
                    // Providers explicitly declare which replacements can target the stock archive.
                    if (Collection.IsStockModelPack(mod) && Paths.Equals(namedImage, "gta3d.img") &&
                        !imageOrder.Any(path => Paths.Equals(Path.GetFileName(path), namedImage)))
                        namedImage = null;
                    string target = namedImage == null ? ResolveLoose(paths, mounts, registeredByName, byName, relative, name, gta2000) : null;
                    Mod owner;
                    string destination = target ?? relative;
                    // Resolve a whole TXD first, then its named textures within
                    // this priority group. A higher-priority owner still wins.
                    bool texturePatch = asset.Key.StartsWith(@"texture-overlays\", StringComparison.OrdinalIgnoreCase);
                    if (owners != null && destination != null && owners.TryGetValue(destination, out owner) &&
                        (texturePatch ? owner.Priority > mod.Priority : ModPriorities.Wins(owner, mod))) continue;
                    if (asset.Key.StartsWith(@"collision-overlays\", StringComparison.OrdinalIgnoreCase))
                    {
                        if (relative == null || !Paths.Equals(target, relative) || !Paths.Equals(extension, ".col"))
                            throw new InvalidDataException("Collision overlay needs a matching sector COL: " + asset.Key);
                        List<string> overlays;
                        if (!collisionOverlays.TryGetValue(target, out overlays))
                            collisionOverlays[target] = overlays = new List<string>();
                        overlays.Add(asset.Value);
                        continue;
                    }
                    if (texturePatch)
                    {
                        if (namedImage != null && Paths.Equals(extension, ".txd"))
                        {
                            string archive = ChooseImage(images, imageOrder, namedImage, name, gta2000, false);
                            if (archive == null) throw new InvalidDataException("Missing streamed TXD: " + asset.Key);
                            Dictionary<string, List<string>> members;
                            if (!streamedOverlays.TryGetValue(archive, out members))
                                streamedOverlays[archive] = members = new Dictionary<string, List<string>>(Paths);
                            List<string> patches;
                            if (!members.TryGetValue(name, out patches)) members[name] = patches = new List<string>();
                            patches.Add(asset.Value);
                            if (!streams.ContainsKey(archive)) streams[archive] = new Dictionary<string, string>(Paths);
                            continue;
                        }
                        if (!Paths.Equals(extension, ".txd") || target == null || namedImage != null)
                            throw new InvalidDataException("A texture overlay needs a matching loose TXD: " + asset.Key);
                        List<string> overlays;
                        if (!textureOverlays.TryGetValue(target, out overlays))
                            textureOverlays[target] = overlays = new List<string>();
                        overlays.Add(asset.Value);
                        continue;
                    }
                    if (target == null && StreamExtensions.Contains(extension))
                    {
                        string archive = ChooseImage(images, imageOrder, namedImage, name, gta2000, addsDefinitions);
                        if (archive == null && addsDefinitions && (namedImage == null || Paths.Equals(namedImage, "gta3.img")) &&
                            (Paths.Equals(extension, ".dff") || Paths.Equals(extension, ".txd")))
                        {
                            string primary = gta2000 ? Gta3d : StockImage;
                            if (images.ContainsKey(primary)) archive = primary;
                        }
                        if (archive != null)
                        {
                            Dictionary<string, string> members;
                            if (!streams.TryGetValue(archive, out members))
                                streams.Add(archive, members = new Dictionary<string, string>(Paths));
                            Add(members, name, asset.Value);
                            continue;
                        }
                    }
                    if (target == null)
                    {
                        target = relative;
                        string command = Paths.Equals(extension, ".ide") ? "IDE " :
                            Paths.Equals(extension, ".ipl") ? "IPL " : Paths.Equals(extension, ".col") ? "COLFILE 0 " :
                            Paths.Equals(extension, ".zon") && edition.Engine == "re3" ? "MAPZONE " : null;
                        if (target == null && namedImage == null && command != null)
                            target = Path.Combine("data", "mods", mod.Id, name);
                        if (target == null && (Paths.Equals(extension, ".img") || Paths.Equals(extension, ".dir")))
                            target = Path.Combine("models", name);
                        if (target == null)
                            throw new InvalidDataException("Cannot place " + name + " from " + mod.Name +
                                ". This preset has no matching resource.");
                        if (Paths.Equals(extension, ".img") && target.StartsWith("models\\", StringComparison.OrdinalIgnoreCase))
                            command = "CDIMAGE ";
                        if (command != null) datExtras.Add(command + target.Replace('\\', '/'));
                    }
                    // Collision patches still follow ordinary folder order.
                    collisionOverlays.Remove(target);
                    Add(direct, target, asset.Value);
                    if (edition.Engine == "reVC" && ViceTexturePaths.Contains(target))
                        nativeTextures[target] = Path.Combine("modloader", mod.Id, target);
                }
            }

            foreach (var archive in streams)
                if (direct.ContainsKey(archive.Key) || direct.ContainsKey(Path.ChangeExtension(archive.Key, ".dir")))
                    throw new InvalidDataException("A whole archive and loose entries both replace " + archive.Key + ".");
            foreach (var asset in direct)
            {
                string nativePath;
                string target = Path.Combine(root, nativeTextures.TryGetValue(asset.Key, out nativePath) ? nativePath : asset.Key);
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                string text = target + ".drop-in-labels";
                if (Paths.Equals(Path.GetExtension(target), ".gxt") && File.Exists(target) &&
                    FrontendText.RestoreMissingLabels(asset.Value, target, text))
                {
                    Collection.MoveToSession(text, target);
                }
                else if (edition.ContentPreset == "GTA III Beta" &&
                         mods.Any(m => BetaJobs.PedIndex(m.Id, asset.Key) && m.DropInAssets.Values.Contains(asset.Value, Paths)))
                    BetaJobs.StagePedIndex(asset.Value, target);
                else if (mount != null && BetaMount.Linkable(asset.Key))
                {
                    if (Paths.Equals(asset.Key, StockImage)) mount.ResetStreams();
                    File.Delete(target);
                    Collection.LinkOrCopy(asset.Value, target, handles);
                }
                else Collection.ReplaceFile(asset.Value, target, sessionOnly: true);
            }
            foreach (var overlay in collisionOverlays)
                MergeCollision(Path.Combine(root, overlay.Key), overlay.Value);
            foreach (var overlay in textureOverlays)
            {
                string nativePath;
                string path = Path.Combine(root, nativeTextures.TryGetValue(overlay.Key, out nativePath) ? nativePath : overlay.Key);
                MergeTextureOverlays(path, overlay.Value);
            }
            foreach (var archive in streams)
            {
                string image = Path.Combine(root, archive.Key);
                string index = Path.ChangeExtension(image, ".dir");
                if (mount != null && Paths.Equals(archive.Key, StockImage))
                {
                    Dictionary<string, List<string>> overlays;
                    if (streamedOverlays.TryGetValue(archive.Key, out overlays))
                    {
                        foreach (var item in overlays)
                        {
                            string previous;
                            string merged = Path.Combine(root, Guid.NewGuid().ToString("N") + ".txd");
                            try
                            {
                                if (archive.Value.TryGetValue(item.Key, out previous) || mount.Streams.TryGetValue(item.Key, out previous))
                                    File.Copy(previous, merged);
                                else ArchiveReuse.ExtractTxd(image, item.Key, merged);
                                MergeTextureOverlays(merged, item.Value, true);
                                mount.Stream(item.Key, merged, handles);
                                archive.Value.Remove(item.Key);
                            }
                            finally { if (File.Exists(merged)) File.Delete(merged); }
                        }
                    }
                    var models = archive.Value.Where(p => BetaMount.Model(p.Key)).ToList();
#if RNC_STANDALONE
                    mount.StageModels(models, handles);
#else
                    foreach (var pair in models) mount.Stream(pair.Key, pair.Value, handles);
#endif
                    foreach (var pair in models) archive.Value.Remove(pair.Key);
                    if (archive.Value.Count == 0) continue;
                }
                // Only the first patch must detach the shared base. Later priority groups
                // see the private, already patched pair. Whole-pair replacements are private too.
                if (detachedImages.Add(image))
                {
                    Collection.ReplaceFile(image, image, sessionOnly: true);
                    Collection.ReplaceFile(index, index, sessionOnly: true);
                }
                Dictionary<string, List<string>> patches;
                if ((mount != null && Paths.Equals(archive.Key, StockImage)) || !streamedOverlays.TryGetValue(archive.Key, out patches))
                {
                    ArchiveReuse.ApplyLooseReplacements(image, archive.Value, true);
                    continue;
                }
                string temporary = Path.Combine(root, Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(temporary);
                try
                {
                    foreach (var member in patches)
                    {
                        string source, output = Path.Combine(temporary, member.Key);
                        if (archive.Value.TryGetValue(member.Key, out source)) File.Copy(source, output);
                        else ArchiveReuse.ExtractTxd(image, member.Key, output);
                        MergeTextureOverlays(output, member.Value, true);
                        archive.Value[member.Key] = output;
                    }
                    ArchiveReuse.ApplyLooseReplacements(image, archive.Value, true);
                }
                finally { Directory.Delete(temporary, true); }
            }
            if (datExtras.Count != 0)
            {
                int imageLimit = gta2000 ? 16 : 8;
                var newImages = datExtras.Where(line => line.StartsWith("CDIMAGE ", StringComparison.Ordinal))
                    .Select(line => line.Substring(8).Replace('/', '\\')).Distinct(Paths).ToList();
                if (newImages.Count != 0 && (imageOrder.Count(path => paths.Contains(path)) + newImages.Count > imageLimit ||
                    newImages.Any(path => Encoding.Default.GetByteCount(path) > 63)))
                    throw new InvalidDataException("The selected game has no room for those IMG paths. Shorten the path or use fewer archive mods.");
                RegisterExtras(Path.Combine(root, dat), datExtras);
            }
        }

        static IEnumerable<KeyValuePair<string, byte[]>> CollisionRecords(string path)
        {
            using (var input = new BinaryReader(File.OpenRead(path)))
                while (input.BaseStream.Position < input.BaseStream.Length)
                {
                    long start = input.BaseStream.Position;
                    if (input.ReadUInt32() != 0x4C4C4F43)
                        throw new InvalidDataException("Expected a GTA III COLL record in " + path);
                    int size = input.ReadInt32();
                    if (size < 64 || size > input.BaseStream.Length - input.BaseStream.Position)
                        throw new InvalidDataException("Invalid collision record in " + path);
                    input.BaseStream.Position = start;
                    byte[] record = input.ReadBytes(checked(size + 8));
                    string name = Encoding.ASCII.GetString(record, 8, 22).Split('\0')[0];
                    yield return new KeyValuePair<string, byte[]>(name, record);
                }
        }

        static void MergeCollision(string target, List<string> sources)
        {
            var replacements = new Dictionary<string, byte[]>(Paths);
            foreach (string source in sources)
                foreach (var record in CollisionRecords(source))
                {
                    // The Portland View overlay includes an unrelated land mesh for
                    // a different city layout. Its wall extends 2.73 m into the
                    // Chinatown alley. Keep the matching base record for this exact
                    // payload, allowing corrected or custom replacements through.
                    if (Paths.Equals(record.Key, "ind_land124") && Paths.Equals(Path.GetFileName(target), "industse.col"))
                    {
                        using (var sha = SHA256.Create())
                            if (Paths.Equals(BitConverter.ToString(sha.ComputeHash(record.Value)).Replace("-", ""),
                                "fe42410bb6fa5f8e14b548d05f6099471d2b1c41870d2a4e3e27965ef7008cba")) continue;
                    }
                    replacements[record.Key] = record.Value;
                }
            string temp = target + ".collision-overlay.tmp";
            try {
                using (var output = File.Open(temp, FileMode.CreateNew, FileAccess.Write))
                    foreach (var record in CollisionRecords(target))
                    {
                        byte[] bytes;
                        if (replacements.TryGetValue(record.Key, out bytes)) replacements.Remove(record.Key);
                        else bytes = record.Value;
                        output.Write(bytes, 0, bytes.Length);
                    }
                if (replacements.Count != 0)
                    throw new InvalidDataException("Collision model missing from " + target + ": " + replacements.Keys.First());
                Collection.MoveToSession(temp, target);
            } finally { if (File.Exists(temp)) File.Delete(temp); }
        }

        // A PC TXD consists of one dictionary with one named native chunk per texture.
        // Keep the destination's header, order, texture count and extensions.
        static List<ArraySegment<byte>> DictionaryParts(byte[] data)
        {
            if (data.Length < 12 || BitConverter.ToInt32(data, 0) != 0x16 ||
                BitConverter.ToInt32(data, 4) != data.Length - 12)
                throw new InvalidDataException("Expected a RenderWare texture dictionary.");
            var parts = new List<ArraySegment<byte>>();
            for (int p = 12; p < data.Length;)
            {
                if (data.Length - p < 12) throw new InvalidDataException("Short TXD chunk.");
                int size = BitConverter.ToInt32(data, p + 4);
                if (size < 0 || size > data.Length - p - 12) throw new InvalidDataException("Invalid TXD chunk size.");
                parts.Add(new ArraySegment<byte>(data, p, size + 12));
                p += size + 12;
            }
            return parts;
        }

        static string TextureName(ArraySegment<byte> part)
        {
            byte[] data = part.Array;
            int p = part.Offset;
            if (BitConverter.ToInt32(data, p) != 0x15) return null;
            if (part.Count < 64 || BitConverter.ToInt32(data, p + 12) != 1 ||
                BitConverter.ToInt32(data, p + 16) < 40 || BitConverter.ToInt32(data, p + 16) > part.Count - 24 ||
                (BitConverter.ToInt32(data, p + 24) != 8 && BitConverter.ToInt32(data, p + 24) != 9))
                throw new InvalidDataException("Expected a PC native texture.");
            return Encoding.ASCII.GetString(data, p + 32, 32).Split('\0')[0];
        }

        internal static string FirstTextureName(string file)
        {
            try
            {
                return DictionaryParts(File.ReadAllBytes(file)).Select(TextureName).FirstOrDefault(n => !String.IsNullOrEmpty(n));
            }
            catch (InvalidDataException) { return null; }
        }

        internal static void MergeTextureOverlays(string destination, List<string> sources, bool allowVariants = false)
        {
            byte[] baseline = File.ReadAllBytes(destination);
            var chunks = DictionaryParts(baseline);
            var names = new HashSet<string>(chunks.Select(TextureName).Where(name => name != null), Paths);
            var replacements = new Dictionary<string, ArraySegment<byte>>(Paths);
            foreach (string source in sources)
            {
                var seen = new HashSet<string>(Paths);
                foreach (var part in DictionaryParts(File.ReadAllBytes(source)))
                {
                    string name = TextureName(part);
                    if (name == null || (allowVariants && !names.Contains(name))) continue;
                    if (name.Length == 0 || !seen.Add(name))
                        throw new InvalidDataException("Conflicting texture overlay in " + source + ": " + name);
                    replacements[name] = part;
                }
                if (allowVariants && seen.Count == 0)
                    throw new InvalidDataException("No matching texture variant from " + source + " in " + destination);
            }
            for (int i = 0; i < chunks.Count; ++i)
            {
                string name = TextureName(chunks[i]);
                ArraySegment<byte> replacement;
                if (name == null || !replacements.TryGetValue(name, out replacement)) continue;
                chunks[i] = replacement;
                replacements.Remove(name);
            }
            if (replacements.Count != 0)
                throw new InvalidDataException("Missing texture in " + destination + ": " + replacements.Keys.First());
            string temp = destination + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                using (var writer = new BinaryWriter(File.Create(temp)))
                {
                    writer.Write(baseline, 0, 4);
                    writer.Write(chunks.Sum(part => part.Count));
                    writer.Write(baseline, 8, 4);
                    foreach (var part in chunks) writer.Write(part.Array, part.Offset, part.Count);
                }
                Collection.MoveToSession(temp, destination);
            }
            finally { if (File.Exists(temp)) File.Delete(temp); }
        }

        // Match a loose file exactly as startup does when the consumer has a
        // unique game path. Archive members and patches are separate resources.
        internal static string LiveSource(Mod mod, string key, bool unique)
        {
            if (mod.DropInAssets == null)
            {
                if (String.IsNullOrEmpty(mod.AssetRoot)) return null;
                string file = Path.Combine(mod.AssetRoot, key);
                return File.Exists(file) ? file : null;
            }
            string path;
            if (mod.DropInAssets.TryGetValue(key, out path)) return path;
            foreach (var item in mod.DropInAssets)
            {
                if (!Paths.Equals(Path.GetFileName(item.Key), Path.GetFileName(key)) ||
                    item.Key.StartsWith(@"texture-overlays\", StringComparison.OrdinalIgnoreCase) ||
                    item.Key.IndexOf(@".img\", StringComparison.OrdinalIgnoreCase) >= 0) continue;
                string relative = GameRelative(item.Key);
                if (Paths.Equals(relative, key) || (unique && relative == null)) return item.Value;
            }
            return null;
        }

        static string GameRelative(string path)
        {
            string[] parts = path.Split('\\');
            for (int i = 0; i < parts.Length - 1; ++i)
                if (GameFolders.Contains(parts[i]) && !parts.Skip(i).Take(parts.Length - i - 1)
                    .Any(part => Paths.Equals(Path.GetExtension(part), ".img")))
                    return string.Join("\\", parts.Skip(i));
            return null;
        }

        static string ResolveLoose(HashSet<string> paths, Dictionary<string, string> mounts,
                                   ILookup<string, string> registered, ILookup<string, string> byName,
                                   string relative, string name, bool gta2000)
        {
            string matching;
            if (relative != null && mounts.TryGetValue(relative, out matching)) return matching;
            if (relative == null)
            {
                matching = mounts.Keys.FirstOrDefault(path => Paths.Equals(Path.GetFileName(path), name));
                if (matching != null) return mounts[matching];
            }
            if (gta2000 && relative != null)
            {
                foreach (string prefix in new[] { CampaignWorld, CampaignShared })
                {
                    matching = Path.Combine(prefix, relative);
                    if (paths.Contains(matching)) return matching;
                }
            }
            if (relative != null && paths.Contains(relative)) return relative;
            matching = registered[name].FirstOrDefault();
            if (matching != null) return matching;
            if (relative != null) return null;
            var candidates = byName[name].ToList();
            if (gta2000)
            {
                matching = candidates.FirstOrDefault(path => path.StartsWith(CampaignWorld + "\\", StringComparison.OrdinalIgnoreCase)) ??
                    candidates.FirstOrDefault(path => path.StartsWith(CampaignShared + "\\", StringComparison.OrdinalIgnoreCase));
                if (matching != null) return matching;
            }
            return candidates.Count == 1 ? candidates[0] : null;
        }

        static string ChooseImage(Dictionary<string, HashSet<string>> images, List<string> imageOrder, string namedImage,
                                  string member, bool gta2000, bool addsDefinitions)
        {
            if (namedImage != null && !(gta2000 && Paths.Equals(namedImage, "gta3.img")))
            {
                return imageOrder.FirstOrDefault(path => Paths.Equals(Path.GetFileName(path), namedImage) &&
                    images.ContainsKey(path) && (addsDefinitions || images[path].Contains(member)));
            }
            return imageOrder.FirstOrDefault(path => images.ContainsKey(path) && images[path].Contains(member));
        }

        static Dictionary<string, string> ReadMounts(string root, bool gta2000)
        {
            var mounts = new Dictionary<string, string>(Paths);
            string manifest = Path.Combine(root, Campaign, "assets.mounts");
            if (!gta2000 || !File.Exists(manifest)) return mounts;
            foreach (string line in File.ReadLines(manifest))
            {
                if (line.Length == 0 || line[0] == '#') continue;
                string[] fields = line.Split('\t');
                if (fields.Length != 2) continue;
                string target = fields[1].Replace('/', '\\');
                if (target.StartsWith("modloader\\", StringComparison.OrdinalIgnoreCase) &&
                    !target.Split('\\').Contains("..") && !target.Contains(":"))
                    mounts[fields[0].Replace('/', '\\')] = target;
            }
            return mounts;
        }

        static IEnumerable<string> ReadDatPaths(string dat, params string[] commands)
        {
            if (!File.Exists(dat)) yield break;
            foreach (string line in File.ReadLines(dat, Encoding.Default))
            {
                string[] parts = line.Trim().Split(new[] {' ', '\t'}, 2, StringSplitOptions.RemoveEmptyEntries);
                if (parts.Length != 2 || !commands.Contains(parts[0], Paths)) continue;
                string path = parts[1].TrimStart();
                if (Paths.Equals(parts[0], "COLFILE"))
                {
                    int space = path.IndexOfAny(new[] {' ', '\t'});
                    if (space < 0) continue;
                    path = path.Substring(space + 1).TrimStart();
                }
                yield return path.Replace('/', '\\');
            }
        }

        static void RegisterExtras(string path, List<string> extras)
        {
            if (!File.Exists(path)) throw new InvalidDataException("Cannot register mod files without " + path);
            var lines = File.ReadAllLines(path, Encoding.Default).ToList();
            var existing = new HashSet<string>(lines.Select(line => line.Trim().Replace('\\', '/')), Paths);
            var additions = extras.Where(line => existing.Add(line)).ToList();
            int firstPlacement = lines.FindIndex(line => line.TrimStart().StartsWith("IPL ", StringComparison.OrdinalIgnoreCase));
            if (firstPlacement < 0) firstPlacement = lines.FindIndex(line => Paths.Equals(line.Trim(), "EXIT"));
            if (firstPlacement < 0) firstPlacement = lines.Count;
            lines.InsertRange(firstPlacement, additions.Where(line => !line.StartsWith("CDIMAGE ", StringComparison.Ordinal))
                .OrderBy(line => Array.IndexOf(MapOrder, line.Split(' ')[0])));
            lines.InsertRange(firstPlacement, additions.Where(line => line.StartsWith("CDIMAGE ", StringComparison.Ordinal)));
            string temporary = path + ".drop-in";
            File.WriteAllLines(temporary, lines, Encoding.Default);
            Collection.MoveToSession(temporary, path);
        }

        static void Add(Dictionary<string, string> files, string target, string source)
        {
            string other;
            if (files.TryGetValue(target, out other))
            {
                // Independent map sectors can opt out of the same precomputed visibility cache.
                if (Paths.Equals(target, @"data\cullzone.dat") && new FileInfo(other).Length == 0 &&
                    new FileInfo(source).Length == 0) return;
                // Providers arrive in loader order. Last installed wins a tie.
                files[target] = source;
                return;
            }
            files.Add(target, source);
        }

    }
}
