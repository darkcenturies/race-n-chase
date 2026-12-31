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
        static bool OutputValidation(XElement recipes)
        {
            return recipes != null && (string)recipes.Attribute("validation") == "outputs";
        }

        // A stamp certifies that these inputs produced the expected outputs
        // for this recipe, never that their complete contents are identical.
        static string ReceiptDigest(XElement entry)
        {
            return entry.Name == "source" && OutputValidation(entry.Parent)
                ? "input:" + (string)entry.Attribute("path") : (string)entry.Attribute("sha");
        }

        internal sealed class ModelIndex
        {
            readonly Dictionary<string, Tuple<long,long>> entries =
                new Dictionary<string, Tuple<long,long>>(StringComparer.OrdinalIgnoreCase);

            internal ModelIndex(string originalRoot)
            {
                long length = new FileInfo(CheckedPath(originalRoot, "models/gta3.img")).Length;
                using (var file = new BinaryReader(OpenForVerification(CheckedPath(originalRoot, "models/gta3.dir"))))
                {
                    if (file.BaseStream.Length == 0 || file.BaseStream.Length % 32 != 0)
                        throw new InvalidDataException("Incomplete models/gta3.dir.");
                    while (file.BaseStream.Position < file.BaseStream.Length)
                    {
                        long start = file.ReadUInt32() * 2048L, size = file.ReadUInt32() * 2048L;
                        byte[] field = file.ReadBytes(24);
                        if (size == 0) continue; // Stock GTA III has empty placeholders.
                        int end = Array.IndexOf(field, (byte)0);
                        if (end < 0) end = field.Length;
                        string name = System.Text.Encoding.ASCII.GetString(field, 0, end);
                        if (end == 0 || field.Take(end).Any(c => c < 32 || c >= 127) ||
                            start > length - size || entries.ContainsKey(name))
                            throw new InvalidDataException("Invalid or duplicate model entry in models/gta3.dir: " + name);
                        entries.Add(name, Tuple.Create(start, size));
                    }
                }
            }

            internal long Position(XElement part, long length)
            {
                string name = (string)part.Attribute("member");
                long offset = (long?)part.Attribute("offset") ?? -1;
                Tuple<long,long> entry;
                if (String.IsNullOrEmpty(name) || !entries.TryGetValue(name, out entry) ||
                    offset < 0 || length <= 0 || offset > entry.Item2 - length)
                    throw new InvalidDataException("Missing or incomplete model in models/gta3.img: " + name);
                return entry.Item1 + offset;
            }
        }
#endif

        static bool Matches(Stream stream, XElement entry)
        {
#if STANDALONE
            using (var sha = new SHA256Cng())
#else
            using (var sha = SHA256.Create())
#endif
            {
                string hash = BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
                return hash == (string)entry.Attribute("sha");
            }
        }

        static void Verify(Stream stream, XElement entry)
        {
            if (!Matches(stream, entry))
                throw new InvalidDataException("Unexpected file " + entry.Attribute("path").Value +
                    ". Use the matching clean classic PC data and a fresh extraction of this Beta.");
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
        static XElement checkedRecipes;
        static bool outputsReady;

        internal static bool VerifiedOutputs(string path)
        {
            return outputsReady && String.Equals(validatedRoot, Path.GetFullPath(path), StringComparison.OrdinalIgnoreCase);
        }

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
                    else if (item.Before != null && element == "source" && OutputValidation(recipes))
                        throw new InvalidDataException("Game data changed during setup. Restart to check " + relative + ".");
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
                    int count = checked((int)input.Length);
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
        // A single read path serves both installation and compatibility checks.
        // Look up models by name, never assume that an IMG retained its sector order.
        sealed class GameInputs : IDisposable
        {
            readonly string root;
            readonly Dictionary<string, FileStream> streams = new Dictionary<string, FileStream>();
            readonly byte[] buffer = new byte[64 * 1024];
            ModelIndex index;
            internal GameInputs(string root) { this.root = root; }
            internal ModelIndex Index { get { return index ?? (index = new ModelIndex(root)); } }

            internal FileStream Open(string path)
            {
                FileStream input;
                if (!streams.TryGetValue(path, out input))
                {
                    input = File.OpenRead(CheckedPath(root, path));
                    streams.Add(path, input);
                }
                return input;
            }

            internal void Copy(XElement part, Stream output)
            {
                string key = (string)part.Attribute("source");
                int remaining = (int)part.Attribute("size");
                long start = key == "models/gta3.img" && part.Attribute("member") != null
                    ? Index.Position(part, remaining) : (long?)part.Attribute("start") ?? 0;
                var input = Open(key);
                if (start < 0 || remaining <= 0 || start > input.Length - remaining)
                    throw new InvalidDataException("Incomplete game data in " + key + ".");
                if (input.Position != start) input.Position = start;
                while (remaining > 0)
                {
                    int count = input.Read(buffer, 0, Math.Min(remaining, buffer.Length));
                    if (count == 0) throw new InvalidDataException("Incomplete game data in " + key + ".");
                    output.Write(buffer, 0, count);
                    remaining -= count;
                }
            }

            public void Dispose()
            {
                foreach (var stream in streams.Values) stream.Dispose();
            }
        }

        // If a file differs, validate every output that reads it without
        // touching the installed assets or remembering an unsuccessful choice.
        static void CheckOutputs(string original, XElement xml, XElement layout, HashSet<string> changed)
        {
            if (changed.Count == 0) return;
            string package = AppDomain.CurrentDomain.BaseDirectory;
            var library = ImportLibrary(package, xml);
            var untested = new HashSet<string>(changed);
            var failures = new List<string>();
            using (var sources = new GameInputs(original))
            {
                if (changed.Contains("models/gta3.dir") || changed.Contains("models/gta3.img"))
                {
                    changed.Add("models/gta3.img");
                    var index = sources.Index;
                    untested.Remove("models/gta3.dir");
#if RNC_STANDALONE
                    OriginalPayloads.VerifyModels(layout, index, sources.Open("models/gta3.img"));
#endif
                }
                foreach (var file in xml.Elements("file"))
                {
                    var used = file.Elements("copy").Select(x => (string)x.Attribute("source"))
                        .Where(changed.Contains).Distinct().ToList();
                    if (used.Count == 0) continue;
                    untested.ExceptWith(used);
                    using (var hash = new SHA256Cng())
                    using (var output = new CryptoStream(Stream.Null, hash, CryptoStreamMode.Write))
                    {
                        long length = 0;
                        foreach (var part in file.Elements())
                        {
                            int size = (int)part.Attribute("size");
                            length += size;
                            if (part.Name == "copy") sources.Copy(part, output);
                            else if (part.Name == "literal" || part.Name == "sample")
                            {
                                var data = part.Name == "literal" ? library.Value : Read(package, part);
                                output.Write(data, (int?)part.Attribute("start") ?? 0, size);
                            }
                            else throw new InvalidDataException("Unsupported mixed asset recipe: " + file.Attribute("path").Value);
                        }
                        output.FlushFinalBlock();
                        if (length != (long)file.Attribute("size") ||
                            BitConverter.ToString(hash.Hash).Replace("-", "").ToLowerInvariant() != (string)file.Attribute("sha"))
                            failures.Add(String.Join(", ", used) + " -> " + file.Attribute("path").Value);
                    }
                }
            }
            failures.AddRange(untested);
            if (failures.Count != 0)
                throw new InvalidDataException("Could not rebuild " + failures.Count + " game resource(s). " +
                    "Choose complete classic GTA III or re3 data.\r\n" + String.Join("\r\n", failures.Take(12)));
        }

        static Lazy<byte[]> ImportLibrary(string package, XElement xml)
        {
            return new Lazy<byte[]>(() => {
                var entry = xml.Element("library");
                if (entry == null || (string)entry.Attribute("path") != "engine/import.bin")
                    throw new InvalidDataException("Missing engine import data.");
                return Read(package, entry);
            });
        }

        // Report the requested game file, even if its parent directory is missing.
        // Leave receipt and package failures outside the folder retry loop.
        static void CheckOriginal(string original, XElement source, HashSet<string> previous,
                                  HashSet<string> current, HashSet<string> changed)
        {
            string relative = (string)source.Attribute("path");
            string path = null;
            try
            {
                path = CheckedPath(original, relative);
                using (var stream = OpenForVerification(path))
                {
                    if (!OutputValidation(source.Parent))
                    {
                        CheckData(stream, source, previous, current);
                        return;
                    }
                    // For a fresh selection, a known digest saves a trial rebuild.
                    // On changes to a previously accepted set, recheck dependent
                    // outputs even when just one half of an IMG/DIR pair reverted.
                    string stamp = Stamp(stream, ReceiptDigest(source));
                    if ((stamp == null || !previous.Contains(stamp)) &&
                        (previous.Count != 0 || !Matches(stream, source))) changed.Add(relative);
                    if (stamp != null) current.Add(stamp);
                }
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
        internal static void ValidateImport(string original, XElement recipes = null, string cache = null,
                                            XElement layout = null, Action sourceChecked = null)
        {
            var xml = recipes ?? LoadRecipes();
#if STANDALONE
            validatedRoot = null;
            validatedSources = null;
            checkedRecipes = null;
            outputsReady = false;
            if (cache != null)
            {
                string receipt = CheckedPath(cache, "verified-original.txt");
                var previous = File.Exists(receipt) ? new HashSet<string>(File.ReadAllLines(receipt)) : new HashSet<string>();
                var current = new HashSet<string>();
                BindReceipt(xml, original, previous, current);
                if (OutputValidation(xml))
                {
                    var registration = layout == null ? null : layout.Elements("metadata").SingleOrDefault(e =>
                        (string)e.Attribute("path") == "runtime/original-files.xml");
                    string key = "models|" + (registration == null ? "" : (string)registration.Attribute("sha"));
                    if (!previous.Contains(key)) previous.Clear();
                    current.Add(key);
                    foreach (string marker in FirstLaunch.GameMarkers)
                        if (!File.Exists(CheckedPath(original, marker)))
                            throw new InvalidDataException("Missing " + marker + ". Choose complete classic GTA III or re3 data.");
                }
                var changed = new HashSet<string>();
                foreach (var source in xml.Elements("source"))
                {
                    CheckOriginal(original, source, previous, current, changed);
                    if (sourceChecked != null) sourceChecked();
                }
                CheckOutputs(original, xml, layout, changed);
                SaveReceipt(receipt, previous, current);
                if (OutputValidation(xml)) checkedRecipes = xml;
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
        // A later resource (including a background audio track) can still
        // reject the import. Keep rebuilt files private until both passes agree.
        sealed class PendingFiles : IDisposable
        {
#if STANDALONE
            readonly Dictionary<string,string> paths = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            readonly List<Action<HashSet<string>>> publish = new List<Action<HashSet<string>>>();
            readonly List<string> temporary = new List<string>();

            internal void Add(XElement file, string temp, string target, FileInfo mount, string before)
            {
                string relative = (string)file.Attribute("path");
                lock (paths)
                {
                    paths.Add(relative, temp ?? target);
                    if (temp != null) temporary.Add(temp);
                    publish.Add(current => {
                        if (temp != null)
                        {
                            using (var stream = OpenForVerification(temp, FileShare.Read | FileShare.Delete))
                            {
                                string digest = (string)file.Attribute("sha");
                                if (before == null || before != Stamp(stream, digest)) Verify(stream, file);
                                File.Move(temp, target);
                                if (mount != null) FirstLaunch.Mount(new FileInfo(target), mount, null);
                                string stamp = Stamp(stream, digest);
                                if (stamp != null) current.Add(stamp);
                            }
                        }
                        else if (mount != null) FirstLaunch.Mount(new FileInfo(target), mount, null);
                    });
                }
            }

            internal byte[] Reuse(string root, XElement part)
            {
                string path;
                lock (paths) paths.TryGetValue((string)part.Attribute("path"), out path);
                if (path == null) return Read(root, part);
                byte[] bytes = File.ReadAllBytes(path);
                using (var stream = new MemoryStream(bytes)) Verify(stream, part);
                return bytes;
            }

            internal void Publish(HashSet<string> current)
            {
                foreach (var install in publish) install(current);
            }
#endif
            public void Dispose()
            {
#if STANDALONE
                foreach (string path in temporary) if (File.Exists(path)) File.Delete(path);
#endif
            }
        }

        internal static void Build(string root, string original, string user, string package, XElement recipes = null)
        {
            using (File.Open(CheckedPath(user, "assets.lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None))
            using (var pending = new PendingFiles())
            {
                var xml = recipes ?? LoadRecipes();
                string receipt = CheckedPath(user, "verified-assets.txt");
                var previous = File.Exists(receipt) ? new HashSet<string>(File.ReadAllLines(receipt)) : new HashSet<string>();
                var current = new HashSet<string>();
#if STANDALONE
                validatedAssets = null;
                outputsReady = false;
                BindReceipt(xml, root, previous, current);
                var library = ImportLibrary(package, xml);
#else
                var library = new Lazy<byte[]>(() => Resource("changes"));
#endif
                var files = xml.Elements("file").ToList();
#if RNC_STANDALONE
                // Decode one track at a time alongside the map and SFX. Keep
                // the worker's caches and stamps private until both passes succeed.
                var tracks = IndependentTracks(root, files);
                if (tracks.Count != 0)
                {
                    var stamps = new HashSet<string>();
                    var worker = System.Threading.Tasks.Task.Run(() =>
                        BuildFiles(pending, root, original, package, xml, tracks, library, previous, stamps, false));
                    try
                    {
                        BuildFiles(pending, root, original, package, xml, files.Except(tracks), library, previous, current, true);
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
                    BuildFiles(pending, root, original, package, xml, files, library, previous, current, true);
#if STANDALONE
                pending.Publish(current);
#endif
                // Failed checks must never advance the receipt.
                SaveReceipt(receipt, previous, current);
#if STANDALONE
                validatedAssets = current;
                outputsReady = checkedRecipes == xml && String.Equals(validatedRoot, Path.GetFullPath(original),
                    StringComparison.OrdinalIgnoreCase) && validatedSources.Contains(Fingerprint(xml) + "|" + validatedRoot);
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

        static void BuildFiles(PendingFiles pending, string root, string original, string package, XElement xml,
            IEnumerable<XElement> files, Lazy<byte[]> library, HashSet<string> previous, HashSet<string> current, bool owner)
        {
#if STANDALONE
            using (var game = OutputValidation(xml) ? new GameInputs(original) : null)
            {
#endif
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
                    if (install != null) pending.Add(file, null, path, outputs.Resolve(relative), null);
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
#if STANDALONE
                                if (game != null)
                                {
                                    if (!sources.ContainsKey(key)) throw new InvalidDataException("Undeclared input " + key);
                                    game.Copy(part, output);
                                    continue;
                                }
#endif
                                if (!inputs.TryGetValue(key, out data))
                                    inputs[key] = data = Read(original, sources[key]);
                            }
                            else if (part.Name == "reuse")
                            {
                                string key = (string)part.Attribute("path");
                                if (!inputs.TryGetValue("package/" + key, out data))
#if STANDALONE
                                    inputs["package/" + key] = data = pending.Reuse(root, part);
#else
                                    inputs["package/" + key] = data = Read(root, part);
#endif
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
                    using (var generated = OpenForVerification(temp))
                    {
                        Verify(generated, file);
                        pending.Add(file, temp, path, install == null ? null : outputs.Resolve(relative),
                                    Stamp(generated, (string)file.Attribute("sha")));
                        temp = null; // PendingFiles now owns cleanup.
                    }
#else
                    File.Move(temp, path);
#endif
                }
                finally { if (File.Exists(temp)) File.Delete(temp); }
            }
#if STANDALONE
            }
#endif
        }
    }
}
