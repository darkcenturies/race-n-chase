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
        [DllImport(@"modloader\.data\Flac.dll", CallingConvention = CallingConvention.Cdecl, EntryPoint = "BetaDecodeFlac")]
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
                                                           "modloader", ".data", name + ".gz")))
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

            internal LayoutFiles(string folder) { root = folder; }

            internal FileInfo Resolve(string relative)
            {
                string path = root;
                var parts = relative.Split('/');
                for (int i = 0; i < parts.Length - 1; ++i)
                {
                    path = Combine(path, parts[i]);
                    if (directories.Contains(path)) continue;
                    var flags = new DirectoryInfo(path).Attributes;
                    if (flags == (FileAttributes)(-1)) continue;
                    if ((flags & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != FileAttributes.Directory)
                        throw new InvalidDataException("Expected an ordinary directory " + path);
                    directories.Add(path);
                }
                var file = new FileInfo(Combine(path, parts[parts.Length - 1]));
                var attributes = file.Attributes;
                if (attributes != (FileAttributes)(-1) &&
                    (attributes & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != 0)
                    throw new InvalidDataException("Expected an ordinary file " + file.FullName);
                return file;
            }
        }
#endif

        static void Verify(Stream stream, XElement entry)
        {
            using (var sha = SHA256.Create())
            {
                string hash = BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
                if (hash != (string)entry.Attribute("sha"))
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

        // Only generated data files qualify. Imports and recipe inputs always pass
        // through Verify. Use the same read handle for the change stamp and hash.
        static void CheckGenerated(FileStream stream, XElement entry, HashSet<string> previous, HashSet<string> current)
        {
            const int FileBasicInfo = 0, FileIdInfo = 18;
            BasicInfo info;
            FileId id;
            if (stream.Length != (long)entry.Attribute("size") || stream.Length < 1024 * 1024 ||
                !Basic(stream.SafeFileHandle, FileBasicInfo, out info, Marshal.SizeOf(typeof(BasicInfo))) ||
                !Identity(stream.SafeFileHandle, FileIdInfo, out id, Marshal.SizeOf(typeof(FileId))) ||
                info.Changed <= 0 || (id.Low == 0 && id.High == 0))
            {
                Verify(stream, entry);
                return;
            }
            string stamp = String.Join("|", (string)entry.Attribute("sha"), stream.Length, id.Volume,
                id.Low, id.High, info.Created, info.Written, info.Changed);
            if (!previous.Contains(stamp)) Verify(stream, entry);
            current.Add(stamp);
        }

        static byte[] Read(string root, XElement entry)
        {
            byte[] contents = File.ReadAllBytes(CheckedPath(root, (string)entry.Attribute("path")));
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
            using (var stream = new MemoryStream(Resource("recipes"))) return XElement.Load(stream);
        }

        // Reject a mismatched PC import before it can become the persistent base.
        internal static void ValidateImport(string original, XElement recipes = null)
        {
            var xml = recipes ?? LoadRecipes();
            foreach (var source in xml.Elements("source"))
                using (var stream = File.OpenRead(CheckedPath(original, source.Attribute("path").Value)))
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
                var sources = xml.Elements("source").ToDictionary(e => (string)e.Attribute("path"));
                var inputs = new Dictionary<string, byte[]>();
                string receipt = CheckedPath(user, "verified-assets.txt");
                var previous = File.Exists(receipt) ? new HashSet<string>(File.ReadAllLines(receipt)) : new HashSet<string>();
                var current = new HashSet<string>();
                byte[] changes = null;
                foreach (var file in xml.Elements("file"))
                {
                    string path = CheckedPath(root, (string)file.Attribute("path"));
                    if (File.Exists(path))
                    {
                        using (var existing = File.OpenRead(path)) CheckGenerated(existing, file, previous, current);
                        continue;
                    }
#if STANDALONE
                    XElement patch = file.Element("patch");
                    changes = patch == null ? null : Read(package, patch);
#else
                    if (changes == null) changes = Resource("changes");
#endif
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    string temp = Path.Combine(Path.GetDirectoryName(path), Guid.NewGuid().ToString("N") + ".tmp");
                    try
                    {
                        using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.ReadWrite, FileShare.None))
                        {
                            foreach (var part in file.Elements())
                            {
                                if (part.Name == "patch") continue;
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
                                else if (part.Name == "flac") data = Track(package, part, size);
                                else if (part.Name != "literal") throw new InvalidDataException("Unknown Beta recipe.");
                                output.Write(data, (int?)part.Attribute("start") ?? 0, size);
                            }
                            if (output.Length != (long)file.Attribute("size")) throw new InvalidDataException(path);
                            output.Position = 0;
                            Verify(output, file);
                        }
                        File.Move(temp, path);
                    }
                    finally { if (File.Exists(temp)) File.Delete(temp); }
                }
                // Failed checks must never advance the receipt. Newly decoded files
                // get their final file identity checked on the following launch.
                if (!previous.SetEquals(current))
                {
                    string pending = receipt + "." + Guid.NewGuid().ToString("N") + ".tmp";
                    try
                    {
                        File.WriteAllLines(pending, current);
                        if (File.Exists(receipt)) File.Replace(pending, receipt, null);
                        else File.Move(pending, receipt);
                    }
                    finally { if (File.Exists(pending)) File.Delete(pending); }
                }
            }
        }
    }
}
