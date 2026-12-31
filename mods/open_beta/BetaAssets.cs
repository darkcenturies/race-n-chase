using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Xml.Linq;

namespace GtaCollection
{
    // Recipes are embedded in the paired build. Never patch the player's import.
    static class BetaAssets
    {
#if STANDALONE
        [DllImport(@"engine\Flac.dll", CallingConvention = CallingConvention.Cdecl, EntryPoint = "BetaDecodeFlac")]
        [return: MarshalAs(UnmanagedType.I1)]
        static extern bool DecodeTrack([In] byte[] input, uint length, [Out] byte[] pcm, uint samples, uint channels, uint rate);
#else
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern IntPtr GetModuleHandle(string name);
        [DllImport("kernel32.dll", ExactSpelling = true)]
        static extern IntPtr GetProcAddress(IntPtr module, string name);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        [return: MarshalAs(UnmanagedType.I1)]
        delegate bool Decode([In] byte[] input, uint length, [Out] byte[] pcm, uint samples, uint channels, uint rate);

#endif
        static byte[] Resource(string name)
        {
#if STANDALONE
            using (var stream = File.OpenRead(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,
                                                           "engine", name + ".gz")))
#else
            using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream(name + ".gz"))
#endif
            using (var inflater = new GZipStream(stream, CompressionMode.Decompress))
            using (var buffer = new MemoryStream())
            {
                inflater.CopyTo(buffer);
                return buffer.ToArray();
            }
        }

        static readonly char[] InvalidName = Path.GetInvalidFileNameChars();

        static string Combine(string path, string part)
        {
            if (part.Length == 0 || part.EndsWith(".", StringComparison.Ordinal) ||
                part.EndsWith(" ", StringComparison.Ordinal) || part.IndexOfAny(InvalidName) >= 0)
                throw new InvalidDataException("Invalid package path component " + part);
            return Path.Combine(path, part);
        }

        internal static string CheckedPath(string root, string relative)
        {
            string path = root;
            foreach (string part in relative.Split('/'))
            {
                path = Combine(path, part);
                if ((File.Exists(path) || Directory.Exists(path)) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("Linked package path " + path);
            }
            return path;
        }

#if STANDALONE
        // Scope directory metadata to one locked staging pass. Recheck every
        // leaf, including its link flag, and never cache executable hashes.
        internal sealed class LayoutFiles
        {
            readonly string root;
            readonly HashSet<string> directories = new HashSet<string>(StringComparer.Ordinal);
            readonly Dictionary<string, string> parents = new Dictionary<string, string>(StringComparer.Ordinal);
            readonly Dictionary<string, int> lookups = new Dictionary<string, int>(StringComparer.Ordinal);
            readonly Dictionary<string, FileInfo> inventory = new Dictionary<string, FileInfo>(StringComparer.Ordinal);

            readonly bool batch;

            internal LayoutFiles(string folder, bool batch = false)
            {
                root = Path.GetFullPath(folder);
                this.batch = batch;
            }

            string DirectoryPath(string[] parts, int count, bool create)
            {
                string path = root;
                for (int i = 0; i < count; ++i)
                {
                    path = Combine(path, parts[i]);
                    if (directories.Contains(path)) continue;
                    var flags = new DirectoryInfo(path).Attributes;
                    if (flags == (FileAttributes)(-1))
                    {
                        if (!create) continue;
                        flags = Directory.CreateDirectory(path).Attributes;
                    }
                    if ((flags & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != FileAttributes.Directory)
                        throw new InvalidDataException("Expected an ordinary directory " + path);
                    directories.Add(path);
                }
                return path;
            }

            internal void EnsureDirectory(string relative)
            {
                var parts = relative.Split('/');
                DirectoryPath(parts, parts.Length, true);
            }

            internal FileInfo Resolve(string relative)
            {
                // Large layouts repeat the same nested prefixes hundreds of
                // times. Reuse an exact prefix only after every component
                // passed DirectoryPath in this pass. Always check the leaf.
                int slash = relative.LastIndexOf('/');
                string path = root;
                if (slash >= 0)
                {
                    string parent = relative.Substring(0, slash);
                    if (!parents.TryGetValue(parent, out path))
                    {
                        var parts = parent.Split('/');
                        path = DirectoryPath(parts, parts.Length, false);
                        if (directories.Contains(path)) parents.Add(parent, path);
                    }
                }
                string name = Combine(path, relative.Substring(slash + 1));
                FileInfo file = null;
                // Large art folders have hundreds of rows. Read their metadata
                // in one enumeration. Keep small folders and code on direct reads.
                if (batch && !FirstLaunch.ProgramFile(name) && directories.Contains(path))
                {
                    int count;
                    lookups.TryGetValue(path, out count);
                    lookups[path] = ++count;
                    if (count == 8)
                        foreach (var item in new DirectoryInfo(path).EnumerateFiles())
                            inventory[item.FullName] = item;
                    if (count >= 8 && inventory.TryGetValue(name, out file)) inventory.Remove(name);
                }
                if (file == null) file = new FileInfo(name);
                var attributes = file.Attributes;
                if (attributes != (FileAttributes)(-1) &&
                    (attributes & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != 0)
                    throw new InvalidDataException("Expected an ordinary file " + file.FullName);
                return file;
            }
        }
#endif

        // The framework hashes streams in 4 KiB chunks. Buffer sequential reads
        // below the large object heap threshold. Stamp hits never read the data.
        static FileStream OpenForVerification(string path, FileShare share = FileShare.Read)
        {
            return new FileStream(path, FileMode.Open, FileAccess.Read, share, 64 * 1024, FileOptions.SequentialScan);
        }

#if STANDALONE
        // Only recipe inputs can use a copy digest. The engine independently
        // checks the script, archive and index and can read them outside setup.
        static string CopyDigest(XElement entry)
        {
            if (entry.Name != "source" || entry.Attribute("copySha") == null) return null;
            string path = (string)entry.Attribute("path");
            if (String.Equals(path, "data/main.scm", StringComparison.OrdinalIgnoreCase) ||
                String.Equals(path, "models/gta3.img", StringComparison.OrdinalIgnoreCase) ||
                String.Equals(path, "models/gta3.dir", StringComparison.OrdinalIgnoreCase)) return null;
            return (string)entry.Attribute("copySha");
        }

        static string ReceiptDigest(XElement entry)
        {
            // A successful recipe check must never stand in for proof that
            // the entire original equals a pinned file.
            string used = CopyDigest(entry);
            return used == null ? (string)entry.Attribute("sha") :
                "copy:" + (string)entry.Attribute("path") + ":" + used;
        }

        static IEnumerable<XElement> Copies(XElement entry)
        {
            string name = (string)entry.Attribute("path");
            return entry.Parent.Elements("file").Elements("copy")
                .Where(part => (string)part.Attribute("source") == name);
        }

        // The extra pass only runs on a whole-file mismatch. Verify every
        // requested byte in recipe order, including repeated or overlapping
        // spans, before allowing a different classic PC file into the cache.
        static bool MatchesCopies(Stream stream, XElement entry)
        {
            string expected = CopyDigest(entry);
            if (expected == null || entry.Parent == null) return false;
            using (var hash = new SHA256Cng())
            {
                var buffer = new byte[64 * 1024];
                bool any = false;
                foreach (var part in Copies(entry))
                {
                    int start = (int?)part.Attribute("start") ?? 0;
                    int size = (int)part.Attribute("size");
                    if (start < 0 || size <= 0 || start > stream.Length - size) return false;
                    if (stream.Position != start) stream.Position = start;
                    while (size > 0)
                    {
                        int count = stream.Read(buffer, 0, Math.Min(size, buffer.Length));
                        if (count == 0) return false;
                        hash.TransformBlock(buffer, 0, count, null, 0);
                        size -= count;
                    }
                    any = true;
                }
                hash.TransformFinalBlock(buffer, 0, 0);
                return any && BitConverter.ToString(hash.Hash).Replace("-", "").ToLowerInvariant() == expected;
            }
        }
#endif

        static void Verify(Stream stream, XElement entry)
        {
#if STANDALONE
            using (var sha = new SHA256Cng())
#else
            using (var sha = SHA256.Create())
#endif
            {
                string hash = BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
                if (hash == (string)entry.Attribute("sha")) return;
#if STANDALONE
                if (MatchesCopies(stream, entry)) return;
#endif
                throw new InvalidDataException("Unexpected file " + entry.Attribute("path").Value +
                    ". Use the matching clean classic PC data and a fresh extraction of this Beta.");
            }
        }

        [StructLayout(LayoutKind.Sequential)]
        struct BasicInfo
        {
            public long Created, Accessed, Written, Changed;
            public uint Attributes;
        }

        [StructLayout(LayoutKind.Sequential)]
        struct FileId
        {
            public ulong Volume, Low, High;
        }

        [DllImport("kernel32.dll", EntryPoint = "GetFileInformationByHandleEx")]
        static extern bool Basic(Microsoft.Win32.SafeHandles.SafeFileHandle handle, int kind, out BasicInfo info, int size);

        [DllImport("kernel32.dll", EntryPoint = "GetFileInformationByHandleEx")]
        static extern bool Identity(Microsoft.Win32.SafeHandles.SafeFileHandle handle, int kind, out FileId id, int size);

        // A filename and a preserved modification time alone do not prove
        // identity. Unknown filesystems always take the full hash path.
        internal static string Stamp(FileStream stream, string digest)
        {
            const int FileBasicInfo = 0, FileIdInfo = 18;
            BasicInfo info;
            FileId id;
            if (!Basic(stream.SafeFileHandle, FileBasicInfo, out info, Marshal.SizeOf(typeof(BasicInfo))) ||
                !Identity(stream.SafeFileHandle, FileIdInfo, out id, Marshal.SizeOf(typeof(FileId))) ||
                info.Changed <= 0 || (id.Low == 0 && id.High == 0)) return null;
            return String.Join("|", digest, stream.Length, id.Volume,
                id.Low, id.High, info.Created, info.Written, info.Changed);
        }

        static void CheckData(FileStream stream, XElement entry, HashSet<string> previous, HashSet<string> current)
        {
#if STANDALONE
            var size = (long?)entry.Attribute("size");
            if (size.HasValue && size.Value != stream.Length)
                throw new InvalidDataException("Unexpected file size " + (string)entry.Attribute("path"));
            string stamp = Stamp(stream, ReceiptDigest(entry));
#else
            if (stream.Length != (long)entry.Attribute("size") || stream.Length < 1024 * 1024)
            {
                Verify(stream, entry);
                return;
            }
            string stamp = Stamp(stream, (string)entry.Attribute("sha"));
#endif
            if (stamp == null || !previous.Contains(stamp)) Verify(stream, entry);
            if (stamp != null) current.Add(stamp);
        }

        internal static void SaveReceipt(string receipt, HashSet<string> previous, HashSet<string> current)
        {
            if (previous.SetEquals(current)) return;
            string pending = receipt + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                File.WriteAllLines(pending, current);
                if (File.Exists(receipt)) File.Replace(pending, receipt, null);
                else File.Move(pending, receipt);
            }
            finally { if (File.Exists(pending)) File.Delete(pending); }
        }

#if STANDALONE
        // Both passes share the same parsed recipe document. Invalidate the
        // entire receipt on any recipe change, even if filenames were reused.
        sealed class RecipeKey { internal string Value; }

        static string Fingerprint(XElement xml, byte[] bytes = null)
        {
            var cached = xml.Annotation<RecipeKey>();
            if (cached == null)
            {
                cached = new RecipeKey();
                xml.AddAnnotation(cached);
                xml.Changed += (sender, args) => cached.Value = null;
            }
            if (cached.Value == null)
            {
                if (bytes == null)
                    bytes = System.Text.Encoding.UTF8.GetBytes(xml.ToString(SaveOptions.DisableFormatting));
                using (var sha = SHA256.Create())
                    cached.Value = "recipes-v1|" + Convert.ToBase64String(sha.ComputeHash(bytes));
            }
            return cached.Value;
        }

        static void BindReceipt(XElement xml, string root, HashSet<string> previous, HashSet<string> current)
        {
            string key = Fingerprint(xml) + "|" + Path.GetFullPath(root);
            if (!previous.Contains(key)) previous.Clear();
            current.Add(key);
        }

        static string validatedRoot;
        static HashSet<string> validatedSources;
        static HashSet<string> validatedAssets;

        // Creating or removing an NTFS hard link changes ChangeTime on every
        // name for the file. Keep a read lock across mounting and unmounting,
        // allowing links to be removed but denying writes through any name.
        sealed class MountLocks : IDisposable
        {
            sealed class Held
            {
                internal FileStream Stream;
                internal string Before, Digest, Relative;
            }

            readonly string cache;
            readonly List<Held> held = new List<Held>();
            readonly List<Action> refresh = new List<Action>();

            internal MountLocks(string cache) { this.cache = cache; }

            internal void Track(string root, XElement recipes, string element, string receipt, HashSet<string> verified)
            {
                if (verified == null || !verified.Contains(Fingerprint(recipes) + "|" + Path.GetFullPath(root))) return;
                var files = new LayoutFiles(root);
                var group = new List<Held>();
                foreach (var entry in recipes.Elements(element))
                {
                    string relative = (string)entry.Attribute("path"), digest = ReceiptDigest(entry);
                    var stream = File.Open(files.Resolve(relative).FullName, FileMode.Open, FileAccess.Read,
                                           FileShare.Read | FileShare.Delete);
                    var item = new Held { Stream = stream, Digest = digest, Relative = relative };
                    held.Add(item);
                    item.Before = Stamp(stream, digest);
                    if (verified.Contains(item.Before)) group.Add(item);
                    else stream.Dispose();
                }
                refresh.Add(() => {
                    var current = new HashSet<string>(verified);
                    var paths = new LayoutFiles(root);
                    foreach (var item in group)
                    {
                        string after = Stamp(item.Stream, item.Digest);
                        if (after == null || after == item.Before ||
                            !after.StartsWith(item.Before.Substring(0, item.Before.LastIndexOf('|') + 1),
                                              StringComparison.Ordinal)) continue;
                        // Delete sharing permits replacement. A renamed or
                        // replaced path must pass normal validation next time.
                        var path = paths.Resolve(item.Relative);
                        if (!path.Exists) continue;
                        using (var named = path.Open(FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete))
                            if (Stamp(named, item.Digest) != after) continue;
                        current.Remove(item.Before);
                        current.Add(after);
                    }
                    if (current.SetEquals(verified)) return;
                    string file = CheckedPath(cache, receipt);
                    if (File.Exists(file) && verified.SetEquals(File.ReadAllLines(file)))
                        SaveReceipt(file, verified, current);
                });
            }

            internal void Release()
            {
                foreach (var item in held) item.Stream.Dispose();
                held.Clear();
                refresh.Clear();
            }

            public void Dispose()
            {
                try { foreach (var update in refresh) update(); }
                finally { Release(); }
            }
        }

        internal static IDisposable TrackMounts(string cache, string original, XElement recipes)
        {
            var locks = new MountLocks(cache);
            try
            {
                locks.Track(original, recipes, "source", "verified-original.txt", validatedSources);
                locks.Track(cache, recipes, "file", "verified-assets.txt", validatedAssets);
                return locks;
            }
            catch { locks.Release(); throw; }
        }

        // Recheck identity after staging and before the profile accepts the
        // game. Only this process's successful import can skip the second hash.
        internal static bool ValidatedSource(string original, string relative, string digest)
        {
            if (!String.Equals(validatedRoot, original, StringComparison.OrdinalIgnoreCase)) return false;
            using (var stream = File.OpenRead(CheckedPath(original, relative)))
                return validatedSources.Contains(Stamp(stream, digest));
        }
#endif

        static byte[] Read(string root, XElement entry)
        {
            string path = CheckedPath(root, (string)entry.Attribute("path"));
#if STANDALONE
            // Reconstruction needs the original bytes, but a second SHA pass
            // over the same archive is unnecessary. Use one read handle for
            // both identity and contents. Package inputs still require Verify.
            if (entry.Name == "source" && String.Equals(root, validatedRoot, StringComparison.OrdinalIgnoreCase))
                using (var input = OpenForVerification(path))
                using (var reader = new BinaryReader(input))
                {
                    if (!validatedSources.Contains(Stamp(input, ReceiptDigest(entry)))) Verify(input, entry);
                    input.Position = 0;
                    // A compatible edition may append unrelated data. Only
                    // buffer through the last byte this recipe will consume.
                    int count = CopyDigest(entry) == null ? checked((int)input.Length) :
                        Copies(entry).Max(part => checked(((int?)part.Attribute("start") ?? 0) + (int)part.Attribute("size")));
                    var data = reader.ReadBytes(count);
                    if (data.Length != count) throw new EndOfStreamException(path);
                    return data;
                }
#endif
            byte[] contents = File.ReadAllBytes(path);
            using (var stream = new MemoryStream(contents)) Verify(stream, entry);
            return contents;
        }

        static byte[] Track(string root, XElement entry, int length)
        {
            byte[] input = Read(root, entry);
            byte[] pcm = new byte[length];
#if STANDALONE
            Func<byte[],uint,byte[],uint,uint,uint,bool> decode = DecodeTrack;
#else
            IntPtr address = GetProcAddress(GetModuleHandle(null), "BetaDecodeFlac");
            if (address == IntPtr.Zero) throw new InvalidOperationException("Missing Beta FLAC decoder.");
            var decode = (Decode)Marshal.GetDelegateForFunctionPointer(address, typeof(Decode));
#endif
            if (!decode(input, (uint)input.Length, pcm, (uint)length / 2,
                    (uint)entry.Attribute("channels"), (uint)entry.Attribute("rate")))
                throw new InvalidDataException("Unable to decode " + entry.Attribute("path").Value);
            return pcm;
        }

        internal static XElement LoadRecipes()
        {
            byte[] bytes = Resource("recipes");
            using (var stream = new MemoryStream(bytes))
            {
                var xml = XElement.Load(stream);
#if STANDALONE
                // Hash the decompressed bytes while they are still available.
                Fingerprint(xml, bytes);
#endif
                return xml;
            }
        }

#if STANDALONE
        // Report the requested game file, even if its parent directory is missing.
        // Leave receipt and package failures outside the folder retry loop.
        static void CheckOriginal(string original, XElement source, HashSet<string> previous, HashSet<string> current)
        {
            string relative = (string)source.Attribute("path");
            string path = null;
            try
            {
                path = CheckedPath(original, relative);
                using (var stream = OpenForVerification(path))
                    CheckData(stream, source, previous, current);
            }
            catch (Exception ex)
            {
                string message;
                if (ex is FileNotFoundException || ex is DirectoryNotFoundException)
                    message = "Missing " + relative + ". Check the folder or restore the original game files.";
                else if (ex is InvalidDataException)
                    message = path == null
                        ? "Invalid or linked path for " + relative + ". Choose a folder with the actual game files."
                        : relative + " differs from the supported classic PC file. Use a clean copy of GTA III.";
                else if (ex is PathTooLongException)
                    message = "The path to " + relative + " is too long. Use a shorter installation path.";
                else if (ex is IOException || ex is UnauthorizedAccessException)
                    message = "Cannot read " + relative + ". Close the game and check file access.";
                else throw;
                throw new InvalidDataException(message, ex);
            }
        }
#endif

        // Reject a mismatched PC import before it can become the persistent base.
        internal static void ValidateImport(string original, XElement recipes = null, string cache = null)
        {
            var xml = recipes ?? LoadRecipes();
#if STANDALONE
            validatedRoot = null;
            validatedSources = null;
            if (cache != null)
            {
                string receipt = CheckedPath(cache, "verified-original.txt");
                var previous = File.Exists(receipt) ? new HashSet<string>(File.ReadAllLines(receipt)) : new HashSet<string>();
                var current = new HashSet<string>();
                BindReceipt(xml, original, previous, current);
                foreach (var source in xml.Elements("source"))
                    CheckOriginal(original, source, previous, current);
                SaveReceipt(receipt, previous, current);
                validatedSources = current;
                validatedRoot = Path.GetFullPath(original);
                return;
            }
#endif
            foreach (var source in xml.Elements("source"))
                using (var stream = OpenForVerification(CheckedPath(original, source.Attribute("path").Value)))
                    Verify(stream, source);
        }

#if !STANDALONE
        internal static void Build(string root, string original)
        {
            Build(root, original, PortableBeta.User, root);
        }
#endif
        internal static void Build(string root, string original, string user, string package, XElement recipes = null)
        {
            using (File.Open(CheckedPath(user, "assets.lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None))
            {
                var xml = recipes ?? LoadRecipes();
                string receipt = CheckedPath(user, "verified-assets.txt");
                var previous = File.Exists(receipt) ? new HashSet<string>(File.ReadAllLines(receipt)) : new HashSet<string>();
                var current = new HashSet<string>();
#if STANDALONE
                validatedAssets = null;
                BindReceipt(xml, root, previous, current);
#endif
                var library = new Lazy<byte[]>(() => {
#if STANDALONE
                    var entry = xml.Element("library");
                    if (entry == null || (string)entry.Attribute("path") != "engine/import.bin")
                        throw new InvalidDataException("Missing engine import data.");
                    return Read(package, entry);
#else
                    return Resource("changes");
#endif
                });
                var files = xml.Elements("file").ToList();
#if RNC_STANDALONE
                // Decode one track at a time alongside the map and SFX. Keep
                // the worker's caches and stamps private until both passes succeed.
                var tracks = IndependentTracks(root, files);
                if (tracks.Count != 0)
                {
                    var stamps = new HashSet<string>();
                    var worker = System.Threading.Tasks.Task.Run(() =>
                        BuildFiles(root, original, package, xml, tracks, library, previous, stamps, false));
                    try
                    {
                        BuildFiles(root, original, package, xml, files.Except(tracks), library, previous, current, true);
                        while (!worker.IsCompleted && !((IAsyncResult)worker).AsyncWaitHandle.WaitOne(50))
                            DirectBeta.PumpStartup();
                        worker.GetAwaiter().GetResult();
                        current.UnionWith(stamps);
                    }
                    finally
                    {
                        // Keep the asset lock even if the owner cancels or fails.
                        if (!worker.IsCompleted)
                            try { worker.Wait(); } catch (AggregateException) { }
                    }
                }
                else
#endif
                    BuildFiles(root, original, package, xml, files, library, previous, current, true);
                // Failed checks must never advance the receipt.
                SaveReceipt(receipt, previous, current);
#if STANDALONE
                validatedAssets = current;
#endif
            }
        }

#if RNC_STANDALONE
        internal static List<XElement> IndependentTracks(string root, List<XElement> files)
        {
            var tracks = files.Where(f => f.Element("flac") != null && f.Attribute("install") == null &&
                f.Elements().All(p => p.Name == "literal" || p.Name == "flac") &&
                !File.Exists(CheckedPath(root, (string)f.Attribute("path")))).ToList();
            if (tracks.Count == 0) return tracks;
            // A recipe that feeds another output must retain declaration order.
            var dependencies = new HashSet<string>(files.Elements("reuse").Select(p => (string)p.Attribute("path")),
                                                   StringComparer.OrdinalIgnoreCase);
            tracks.RemoveAll(f => {
                string path = (string)f.Attribute("path");
                return dependencies.Contains(path) || files.Any(other => other != f &&
                    String.Equals(path, (string)other.Attribute("path"), StringComparison.OrdinalIgnoreCase));
            });
            return tracks;
        }
#endif

        static void BuildFiles(string root, string original, string package, XElement xml,
            IEnumerable<XElement> files, Lazy<byte[]> library, HashSet<string> previous, HashSet<string> current, bool owner)
        {
            var sources = xml.Elements("source").ToDictionary(e => (string)e.Attribute("path"));
            var inputs = new Dictionary<string, byte[]>();
#if STANDALONE
            var outputs = new LayoutFiles(root);
            var installed = new LayoutFiles(package);
#endif
#if RNC_STANDALONE
            int assetCount = xml.Elements("file").Count(), assetIndex = 0;
#endif
            foreach (var file in files)
            {
#if RNC_STANDALONE
                if (owner) DirectBeta.Loading(DirectBeta.Step.Assets, assetIndex++, assetCount);
#endif
#if STANDALONE
                string relative = (string)file.Attribute("path");
                string install = (string)file.Attribute("install");
                var target = outputs.Resolve(relative);
                if (install != null)
                {
                    string ext = Path.GetExtension(install).ToLowerInvariant();
                    if (!install.StartsWith("modloader/", StringComparison.Ordinal) ||
                        !relative.StartsWith("modloader/", StringComparison.Ordinal) ||
                        !String.Equals(ext, Path.GetExtension(relative), StringComparison.OrdinalIgnoreCase) ||
                        !new[] { ".txd", ".dff", ".cfg", ".ifp", ".scm", ".gxt" }.Contains(ext))
                        throw new InvalidDataException("Invalid loose asset " + install);
                    target = installed.Resolve(install);
                }
                string path = target.FullName;
                if (target.Exists)
#else
                string path = CheckedPath(root, (string)file.Attribute("path"));
                if (File.Exists(path))
#endif
                {
                    using (var existing = OpenForVerification(path)) CheckData(existing, file, previous, current);
#if STANDALONE
                    if (install != null) FirstLaunch.Mount(target, outputs.Resolve(relative), null);
#endif
                    continue;
                }
                byte[] changes = file.Element("literal") == null ? null : library.Value;
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                string temp = Path.Combine(Path.GetDirectoryName(path), Guid.NewGuid().ToString("N") + ".tmp");
                try
                {
                    using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.ReadWrite, FileShare.None))
                    {
                        foreach (var part in file.Elements())
                        {
                            int size = (int)part.Attribute("size");
                            byte[] data = changes;
                            if (part.Name == "copy")
                            {
                                string key = (string)part.Attribute("source");
                                if (!inputs.TryGetValue(key, out data))
                                    inputs[key] = data = Read(original, sources[key]);
                            }
                            else if (part.Name == "reuse")
                            {
                                string key = (string)part.Attribute("path");
                                if (!inputs.TryGetValue("package/" + key, out data))
                                    inputs["package/" + key] = data = Read(root, part);
                            }
                            else if (part.Name == "sample") data = Read(package, part);
                            else if (part.Name == "flac") data = Track(package, part, size);
                            else if (part.Name != "literal") throw new InvalidDataException("Unknown Beta recipe.");
                            output.Write(data, (int?)part.Attribute("start") ?? 0, size);
                        }
                        if (output.Length != (long)file.Attribute("size")) throw new InvalidDataException(path);
#if !STANDALONE
                        output.Position = 0;
                        Verify(output, file);
#endif
                    }
#if STANDALONE
                    // Capture the final change stamp after the rename, while
                    // retaining the same read-only handle used to verify it.
                    using (var generated = OpenForVerification(temp, FileShare.Read | FileShare.Delete))
                    {
                        Verify(generated, file);
                        File.Move(temp, path);
                        if (install != null) FirstLaunch.Mount(installed.Resolve(install), outputs.Resolve(relative), null);
                        string stamp = Stamp(generated, (string)file.Attribute("sha"));
                        if (stamp != null) current.Add(stamp);
                    }
#else
                    File.Move(temp, path);
#endif
                }
                finally { if (File.Exists(temp)) File.Delete(temp); }
            }
        }
    }
}
