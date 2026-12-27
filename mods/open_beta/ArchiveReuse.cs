using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml.Linq;

namespace GtaCollection
{
    sealed class ArchiveReuse
    {
        const int Sector = 2048;
        static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        static readonly Regex AssetPath = new Regex(@"^(anim|audio|data|flight-cabin|models|movies|skins|text|txd)/(?:[a-z0-9][a-z0-9 ._-]*/)*[a-z0-9][a-z0-9 ._-]*\.img$", RegexOptions.IgnoreCase);
        static readonly Regex Sha256 = new Regex(@"\A[0-9a-f]{64}\z", RegexOptions.IgnoreCase);

        sealed class Entry
        {
            public string Name, Engine, Source, Digest;
        }

        sealed class Image : IDisposable
        {
            readonly Dictionary<string, Tuple<uint, uint>> entries = new Dictionary<string, Tuple<uint, uint>>(Names);
            readonly FileStream stream;
            readonly byte[] buffer = new byte[128 * 1024];

            public Image(string path)
            {
                string index = Path.ChangeExtension(path, ".dir");
                using (var file = new BinaryReader(File.OpenRead(index), Encoding.ASCII))
                {
                    if (file.BaseStream.Length % 32 != 0)
                        throw new InvalidDataException("Incomplete archive directory: " + index);
                    long length = new FileInfo(path).Length;
                    while (file.BaseStream.Position < file.BaseStream.Length)
                    {
                        uint offset = file.ReadUInt32(), sectors = file.ReadUInt32();
                        byte[] field = file.ReadBytes(24);
                        int end = Array.IndexOf(field, (byte)0);
                        string name = end > 0 ? Encoding.ASCII.GetString(field, 0, end) : "";
                        if (!ValidName(name) || ((long)offset + sectors) * Sector > length || entries.ContainsKey(name))
                            throw new InvalidDataException("Invalid entry in " + index + ": " + name);
                        entries.Add(name, Tuple.Create(offset, sectors));
                    }
                }
                stream = File.OpenRead(path);
            }

            public int Count { get { return entries.Count; } }
            public bool Contains(string name) { return entries.ContainsKey(name); }

            public uint Copy(string name, Stream target, SHA256 hash, string expected)
            {
                Tuple<uint, uint> range;
                if (!entries.TryGetValue(name, out range))
                    throw new InvalidDataException("Missing archive entry: " + name + " in " + stream.Name);
                stream.Position = (long)range.Item1 * Sector;
                long remaining = (long)range.Item2 * Sector;
                hash.Initialize();
                while (remaining > 0)
                {
                    int count = stream.Read(buffer, 0, (int)Math.Min(remaining, buffer.Length));
                    if (count == 0) throw new EndOfStreamException("Truncated archive entry: " + name);
                    if (expected != null) hash.TransformBlock(buffer, 0, count, buffer, 0);
                    target.Write(buffer, 0, count);
                    remaining -= count;
                }
                if (expected != null)
                {
                    hash.TransformFinalBlock(new byte[0], 0, 0);
                    string actual = BitConverter.ToString(hash.Hash).Replace("-", "");
                    if (!Names.Equals(expected, actual))
                        throw new InvalidDataException("Original game archive entry has changed: " + name + " in " + stream.Name);
                }
                return range.Item2;
            }

            public void Dispose() { stream.Dispose(); }
        }

        internal static void ExtractTxd(string image, string name, string output)
        {
            using (var source = new Image(image))
            using (var hash = SHA256.Create())
            using (var file = new FileStream(output, FileMode.CreateNew, FileAccess.ReadWrite))
            {
                source.Copy(name, file, hash, null);
                file.Position = 0;
                using (var reader = new BinaryReader(file))
                {
                    if (file.Length < 12 || reader.ReadUInt32() != 0x16)
                        throw new InvalidDataException("Expected a streamed TXD: " + name);
                    long length = 12L + reader.ReadUInt32();
                    if (length > file.Length || file.Length - length >= Sector)
                        throw new InvalidDataException("Invalid streamed TXD length: " + name);
                    file.SetLength(length);
                }
            }
        }

        internal static void ExtractPlayer(string image,string destination)
        {
            ExtractActor(image, destination, "player", "player");
        }

        internal static void ExtractActor(string image, string destination, string actor, string slot)
        {
            using(var source=new Image(image))
            using(var hash=SHA256.Create())
                foreach(string ext in new[]{".dff",".txd"})
                    using(var file=File.Create(Path.Combine(destination,slot + ext)))source.Copy(actor + ext,file,hash,null);
        }

        // Read the original PC player before any profile replacements. The jacket
        // uses the generic bitmap, while the two story outfits own their TXDs.
        internal static bool ExtractReleasePlayer(string models, string destination)
        {
            string image = Path.Combine(models, "gta3.img");
            string bitmap = Path.Combine(models, "generic", "player.bmp");
            if (!File.Exists(bitmap) || !File.Exists(image) || !File.Exists(Path.ChangeExtension(image, ".dir")))
                return false;
            var files = new Dictionary<string, string> {
                { "player.dff", "storyrelease.dff" },
                { "playerp.dff", "storyrelease-p.dff" }, { "playerp.txd", "storyrelease-p.txd" },
                { "playerx.dff", "storyrelease-x.dff" }, { "playerx.txd", "storyrelease-x.txd" }
            };
            using (var source = new Image(image))
            using (var hash = SHA256.Create())
            {
                if (!files.Keys.All(source.Contains)) return false;
                Directory.CreateDirectory(destination);
                foreach (var file in files)
                    using (var output = new FileStream(Path.Combine(destination, file.Value), FileMode.CreateNew))
                        source.Copy(file.Key, output, hash, null);
                File.Copy(bitmap, Path.Combine(destination, "storyrelease.bmp"));
                return true;
            }
        }

        internal static void ExtractRadarTiles(string image, string destination)
        {
            using (var source = new Image(image))
            using (var hash = SHA256.Create())
            {
                for (int i = 0; i < 64; ++i)
                {
                    string name = "radar" + i.ToString("D2") + ".txd";
                    using (var target = File.Create(Path.Combine(destination, name)))
                        source.Copy(name, target, hash, null);
                }
            }
        }

        public readonly string RelativeImage;
        public string RelativeDirectory { get { return Path.ChangeExtension(RelativeImage, ".dir"); } }
        readonly List<Entry> entries;

        ArchiveReuse(string image, List<Entry> entries)
        {
            RelativeImage = image;
            this.entries = entries;
        }

        public IEnumerable<string> RequiredEngines
        {
            get { return entries.Where(entry => entry.Engine != null).Select(entry => entry.Engine).Distinct(); }
        }

        static bool ValidName(string name)
        {
            return name.Length > 0 && name.Length <= 23 && name != "." && name != ".." &&
                name.All(c => c >= ' ' && c < 127 && c != '/' && c != '\\' && c != ':');
        }

        public static IEnumerable<ArchiveReuse> Read(string files)
        {
            string path = Path.Combine(Path.GetDirectoryName(files), "original-archives.xml");
            if (!File.Exists(path)) yield break;
            XElement xml = XElement.Load(path);
            if (xml.Name != "original-archives" || (string)xml.Attribute("schema") != "1")
                throw new InvalidDataException("Unrecognized original archive recipe: " + path);
            var images = new HashSet<string>(Names);
            foreach (XElement image in xml.Elements("archive"))
            {
                string relative = (string)image.Attribute("path") ?? "";
                if (!AssetPath.IsMatch(relative) || !images.Add(relative))
                    throw new InvalidDataException("Invalid or duplicate original archive path: " + relative);
                var names = new HashSet<string>(Names);
                var entries = new List<Entry>();
                foreach (XElement entry in image.Elements("entry"))
                {
                    string name = (string)entry.Attribute("name") ?? "";
                    string engine = (string)entry.Attribute("engine");
                    string source = (string)entry.Attribute("source");
                    string digest = (string)entry.Attribute("sha256");
                    if (!ValidName(name) || !names.Add(name) ||
                        (engine == null ? source != null || digest != null
                         : (engine != "re3" && engine != "reVC") || !ValidName(source ?? "") || !Sha256.IsMatch(digest ?? "")))
                        throw new InvalidDataException("Invalid or duplicate original archive entry: " + name + " in " + relative);
                    entries.Add(new Entry { Name = name, Engine = engine, Source = source, Digest = digest });
                }
                if (!entries.Any(entry => entry.Engine != null))
                    throw new InvalidDataException("An original archive recipe must refer to at least one original entry: " + relative);
                yield return new ArchiveReuse(relative.Replace('/', Path.DirectorySeparatorChar), entries);
            }
        }

        public void Build(string delta, string output, Func<string, string> basePath)
        {
            var originals = new Dictionary<string, Image>();
            try
            {
                foreach (string engine in RequiredEngines)
                    originals.Add(engine, new Image(Path.Combine(basePath(engine), "models", "gta3.img")));
                using (var changed = new Image(delta))
                using (var archive = File.Open(output, FileMode.CreateNew, FileAccess.Write))
                using (var index = new BinaryWriter(File.Open(Path.ChangeExtension(output, ".dir"), FileMode.CreateNew, FileAccess.Write)))
                using (var hash = SHA256.Create())
                {
                    int used = 0;
                    foreach (Entry entry in entries)
                    {
                        uint offset = checked((uint)(archive.Position / Sector));
                        uint length;
                        if (entry.Engine == null)
                        {
                            length = changed.Copy(entry.Name, archive, hash, null);
                            used++;
                        }
                        else length = originals[entry.Engine].Copy(entry.Source, archive, hash, entry.Digest);
                        byte[] name = new byte[24];
                        Encoding.ASCII.GetBytes(entry.Name, 0, entry.Name.Length, name, 0);
                        index.Write(offset);
                        index.Write(length);
                        index.Write(name);
                    }
                    if (used != changed.Count)
                        throw new InvalidDataException("Unlisted entries in the mod archive delta: " + delta);
                }
            }
            finally
            {
                foreach (Image image in originals.Values) image.Dispose();
            }
        }

        static Dictionary<string, int> ReadMemberRecords(string directory, byte[] entries)
        {
            if (entries.Length % 32 != 0)
                throw new InvalidDataException("Incomplete archive directory: " + directory);
            var records = new Dictionary<string, int>(Names);
            for (int offset = 0; offset < entries.Length; offset += 32)
            {
                int end = Array.IndexOf(entries, (byte)0, offset + 8, 24);
                if (end < 0) throw new InvalidDataException("Invalid archive entry: " + directory);
                string name = Encoding.ASCII.GetString(entries, offset + 8, end - offset - 8);
                if (!ValidName(name) || records.ContainsKey(name))
                    throw new InvalidDataException("Invalid or duplicate archive entry: " + name);
                records.Add(name, offset);
            }
            return records;
        }

        internal static HashSet<string> MemberNames(string image)
        {
            string directory = Path.ChangeExtension(image, ".dir");
            return new HashSet<string>(ReadMemberRecords(directory, File.ReadAllBytes(directory)).Keys, Names);
        }

        internal static void ApplyLooseReplacements(string image, Dictionary<string, string> replacements, bool addMembers)
        {
            string directory = Path.ChangeExtension(image, ".dir");
            byte[] entries = File.ReadAllBytes(directory);
            var records = ReadMemberRecords(directory, entries);
            foreach (string name in replacements.Keys.Where(name => !records.ContainsKey(name))
                .OrderBy(name => name, Names))
            {
                if (!addMembers || !ValidName(name))
                    throw new InvalidDataException("The archive has no usable member named " + name + ".");
                int offset = entries.Length;
                Array.Resize(ref entries, offset + 32);
                Encoding.ASCII.GetBytes(name, 0, name.Length, entries, offset + 8);
                records.Add(name, offset);
            }

            using (var archive = File.Open(image, FileMode.Open, FileAccess.Write))
            {
                if (archive.Length % Sector != 0)
                    throw new InvalidDataException("The GTA 2000 archive is missing sector padding: " + image);
                archive.Position = archive.Length;
                // Keep appends sequential. Resizing the file for every small asset
                // flushes the stream and makes the next write seek again.
                byte[] padding = new byte[Sector];
                foreach (var replacement in replacements.OrderBy(file => records[file.Key]))
                {
                    long start = archive.Position;
                    using (var source = File.OpenRead(replacement.Value))
                    {
                        if (source.Length == 0)
                            throw new InvalidDataException("The loose mod file is empty: " + replacement.Value);
                        source.CopyTo(archive);
                    }
                    long sectors = (archive.Position - start + Sector - 1) / Sector;
                    int remaining = (int)(start + sectors * Sector - archive.Position);
                    if (remaining != 0) archive.Write(padding, 0, remaining);
                    int entry = records[replacement.Key];
                    BitConverter.GetBytes(checked((uint)(start / Sector))).CopyTo(entries, entry);
                    BitConverter.GetBytes(checked((uint)sectors)).CopyTo(entries, entry + 4);
                }
            }
            File.WriteAllBytes(directory, entries);
        }
    }
}
