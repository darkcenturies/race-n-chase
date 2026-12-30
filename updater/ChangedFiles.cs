using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace RaceNChase.Updater
{
    // Discover the update from the published ZIP. Only the authenticated inventory
    // determines content. The directory supplies byte offsets, never install paths.
    internal sealed class ChangedFiles
    {
        readonly string source, basis, target, zip;
        readonly ReleaseIndex index;
        readonly byte[] inventory;
        readonly HashSet<string> changed = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string,string> files;
        readonly Action<long,long,Stream> copy;
        Action<string,int> progress;
        long received;
        internal long Bytes { get; private set; }
        internal int Count { get { return changed.Count; } }

        internal static ChangedFiles Plan(Release release, string installed)
        {
            if (release.Private || release.BaseHash == null || release.ManifestHash == null ||
                release.Size > UInt32.MaxValue) return null;
            var asset = release.Files.Last();
            // The release parser requires a GitHub SHA-256 digest for embedded inventories.
            UpdateEngine.CheckArchive(asset.digest.Substring("sha256:".Length));
            var reader = new ReleaseRanges(asset.id, release.Size);
            try { return new ChangedFiles(release, installed, reader.Copy); }
            catch (RangeUnavailableException) { return null; }
        }

        internal ChangedFiles(Release release, string installed, Action<long,long,Stream> read)
        {
            source = UpdateEngine.Local(installed);
            basis = release.BaseHash;
            target = release.ManifestHash;
            zip = release.Zip;
            var old = UpdateEngine.InventoryFiles(source, basis);
            copy = read;
            index = new ReleaseIndex(release.Size, Fetch);
            ReleaseIndex.Entry entry;
            if (!index.Files.TryGetValue(UpdateEngine.Inventory, out entry) || entry.Length <= 0 ||
                entry.Length > 16L << 20) throw new InvalidDataException("Missing or oversized inventory.");
            using (var buffer = new MemoryStream())
            {
                index.Extract(entry, buffer);
                inventory = buffer.ToArray();
                buffer.Position = 0;
                if (!String.Equals(UpdateEngine.Hash(buffer), target, StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("Incorrect release inventory digest.");
            }
            files = UpdateEngine.ParseManifest(new UTF8Encoding(false, true).GetString(inventory));
            if (files.ContainsKey(UpdateEngine.Inventory) || files.Count + 1 != index.Files.Count)
                throw new InvalidDataException("ZIP and inventory disagree.");
            foreach (var pair in files)
            {
                string key = pair.Key, previous;
                if (!index.Files.TryGetValue(key, out entry) || entry.Name != key)
                    throw new InvalidDataException("Missing release file: " + key);
                if (old.TryGetValue(key, out previous) && previous == pair.Value &&
                    File.Exists(Path.Combine(source, key))) continue;
                changed.Add(key);
                Bytes += entry.End - entry.Start;
            }
        }

        void Fetch(long start, long count, Stream output)
        {
            if (progress == null) { copy(start, count, output); return; }
            using (var sink = new ProgressStream(output, n => {
                received += n;
                progress("Downloading changed files", (int)(95 * received / Math.Max(1L, Bytes)));
            })) copy(start, count, sink);
        }

        // Report and allow cancellation even during a large model or symbols file.
        sealed class ProgressStream : Stream
        {
            readonly Stream destination;
            readonly Action<int> advance;
            internal ProgressStream(Stream stream, Action<int> report) { destination = stream; advance = report; }
            public override void Write(byte[] data, int start, int count)
            {
                destination.Write(data, start, count);
                advance(count);
            }
            public override bool CanWrite { get { return true; } }
            public override bool CanRead { get { return false; } }
            public override bool CanSeek { get { return false; } }
            public override void Flush() { destination.Flush(); }
            public override long Length { get { throw new NotSupportedException(); } }
            public override long Position { get { throw new NotSupportedException(); } set { throw new NotSupportedException(); } }
            public override int Read(byte[] data, int start, int count) { throw new NotSupportedException(); }
            public override long Seek(long offset, SeekOrigin origin) { throw new NotSupportedException(); }
            public override void SetLength(long value) { throw new NotSupportedException(); }
        }

        internal void Prepare(string installed, string folder, Action<string,int> report)
        {
            if (!String.Equals(source, UpdateEngine.Local(installed), StringComparison.OrdinalIgnoreCase) ||
                !UpdateEngine.MatchesInventory(source, basis))
                throw new IOException("Installation changed. Check for updates again.");
            if (!UpdateEngine.EmptyFolder(folder)) throw new IOException("Expected an empty download folder.");
            var payload = changed.Union(new[] { "engine/layout.gz", "engine/recipes.gz" }, StringComparer.OrdinalIgnoreCase)
                .Select(k => index.Files[k]).OrderBy(e => e.Start).ToArray();
            long required = payload.Sum(e => e.Length) + payload.Max(e => e.End - e.Start) + 67108864L;
            if (new DriveInfo(Path.GetPathRoot(folder)).AvailableFreeSpace < required)
                throw new IOException("Free more space on the download drive.");
            progress = report;
            received = 0;
            string output = Path.Combine(folder, zip);
            string manifest = Path.ChangeExtension(output, ".manifest.json");
            using (var f = new FileStream(manifest, FileMode.CreateNew, FileAccess.Write)) f.Write(inventory, 0, inventory.Length);
            UpdateEngine.CompleteInventory(manifest, target);
            using (var archive = ZipFile.Open(output, ZipArchiveMode.Create))
            {
                using (var dest = archive.CreateEntry(UpdateEngine.Inventory).Open())
                    dest.Write(inventory, 0, inventory.Length);
                foreach (var entry in payload)
                {
                    using (var dest = archive.CreateEntry(entry.Name, CompressionLevel.NoCompression).Open())
                    {
                        if (changed.Contains(entry.Name)) index.Extract(entry, dest);
                        else using (var f = File.OpenRead(UpdateEngine.Local(Path.Combine(source, entry.Name))))
                            f.CopyTo(dest);
                    }
                }
            }
            if (received != Bytes) throw new InvalidDataException("Unexpected update download size.");
            File.WriteAllText(output + ".sha256", UpdateEngine.Digest(output), Encoding.ASCII);
            report("Ready to verify", 100);
        }

        internal Plan Inspect(string installed, string folder, Action<string,int> report)
        {
            return UpdateEngine.InspectChanges(installed, Path.Combine(folder, zip), report, basis, target);
        }
    }
}
