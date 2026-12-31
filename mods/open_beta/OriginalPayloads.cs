using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Xml.Linq;

namespace GtaCollection
{
    static class OriginalPayloads
    {
        const int Sector = 2048;
        static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        static readonly HashSet<string> ImageTypes = new HashSet<string>(".dff .txd .col .anm .ifp .dat".Split(' '), Names);
        static readonly HashSet<string> AssetTypes = new HashSet<string>(
            ".fxt .pack .val .mounts .adf .bmp .cfg .col .dat .dff .dir .gxt .ide .ifp .img .ipl .jpg .mp3 .raw .scm .sdt .txd .wav .zon .ped .ini .txt .png .mpg .anm .map".Split(' '), Names);

        public static ILookup<string, XElement> Read(string root)
        {
            var manifest = ReleaseData.Read(root, "original-files.xml");
            IEnumerable<XElement> files = Enumerable.Empty<XElement>();
            if (manifest != null)
            {
                if (manifest.Name != "original-files" || (string)manifest.Attribute("schema") != "2")
                    throw new InvalidDataException("Unrecognized original file list.");
#if RNC_STANDALONE
                // Parallel restores share one directory for this selection. The
                // original root is only known when the first copy is requested.
                var models = new ModelBatch();
                foreach (var part in ModelCopies(manifest)) part.AddAnnotation(models);
#endif
                files = manifest.Elements();
            }
            return files.ToLookup(f => (string)f.Attribute("scope") + "/" + (string)f.Attribute("folder"), Names);
        }

        public static IEnumerable<XElement> For(ILookup<string, XElement> files, Mod mod)
        {
            return files[mod.Scope + "/" + Path.GetFileName(Path.GetDirectoryName(mod.AssetRoot))];
        }

        public static IEnumerable<string> Engines(XElement file)
        {
            foreach (string engine in file.Elements().Attributes("engine").Select(a => a.Value).Distinct())
            {
                if (engine != "re3" && engine != "reVC") throw new InvalidDataException("Invalid original game name.");
                yield return engine;
            }
        }

        internal static string Child(string root, string relative)
        {
            if (String.IsNullOrEmpty(relative) || !AssetTypes.Contains(Path.GetExtension(relative)))
                throw new InvalidDataException("Invalid asset: " + relative);
            string path = root;
            foreach (string part in relative.Split('/'))
            {
                if (part.Length == 0 || part.EndsWith(".") || part.EndsWith(" ") || part.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
                    throw new InvalidDataException("Invalid asset path: " + relative);
                path = Path.Combine(path, part);
                if ((File.Exists(path) || Directory.Exists(path)) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("Linked asset path: " + path);
            }
            return path;
        }

        static string Hex(byte[] data) { return BitConverter.ToString(data).Replace("-", "").ToLowerInvariant(); }

        static byte[] Unhex(string hex)
        {
            if (hex.Length % 2 != 0) throw new InvalidDataException("Invalid archive padding.");
            var bytes = new byte[hex.Length / 2];
            for (int i = 0; i < bytes.Length; ++i) bytes[i] = Convert.ToByte(hex.Substring(2*i, 2), 16);
            return bytes;
        }

#if RNC_STANDALONE
        sealed class ModelBatch
        {
            string root;
            BetaAssets.ModelIndex index;

            internal BetaAssets.ModelIndex Get(string original)
            {
                lock (this)
                {
                    if (index == null || !Names.Equals(root, original))
                    {
                        index = new BetaAssets.ModelIndex(original);
                        root = original;
                    }
                    return index;
                }
            }
        }

        static bool ModelCopy(XElement part)
        {
            return part.Name == "copy" && (string)part.Attribute("engine") == "re3" &&
                (string)part.Attribute("source") == "models/gta3.img";
        }

        static IEnumerable<XElement> ModelCopies(XElement manifest)
        {
            return manifest.Elements("file").Elements("copy").Where(ModelCopy);
        }

        static bool Named(XElement part)
        {
            bool member = part.Attribute("member") != null;
            if (member != (part.Attribute("offset") != null))
                throw new InvalidDataException("Incomplete model reference in original-files.xml.");
            return member;
        }

        // Stage writes the registrations concurrently. Check the packaged list
        // directly so a previous installation cannot supply stale positions.
        internal static void VerifyModels(XElement layout, BetaAssets.ModelIndex index, Stream image)
        {
            if (layout == null) return;
            var item = layout.Elements("metadata").SingleOrDefault(e =>
                (string)e.Attribute("path") == "runtime/original-files.xml");
            if (item == null) return;
            byte[] data = Convert.FromBase64String(item.Value);
            using (var hash = new SHA256Cng())
                if (Hex(hash.ComputeHash(data)) != (string)item.Attribute("sha"))
                    throw new InvalidDataException("Changed registration runtime/original-files.xml");
            XElement manifest;
            using (var input = new MemoryStream(data)) manifest = XElement.Load(input);
            if (manifest.Name != "original-files" || (string)manifest.Attribute("schema") != "2")
                throw new InvalidDataException("Unrecognized original file list.");
            long saved = image.Position;
            var buffer = new byte[128 * 1024];
            try
            {
                foreach (var part in ModelCopies(manifest))
                {
                    long start = Named(part) ? index.Position(part, (long)part.Attribute("length")) :
                        (long)part.Attribute("start");
                    CopyVerified(Stream.Null, part, image, start, "models/gta3.img", buffer);
                }
            }
            finally { image.Position = saved; }
        }
#endif

        static void Original(Stream output, XElement entry, Func<string, string> basePath, Dictionary<string, FileStream> inputs, byte[] buffer)
        {
            string original = basePath((string)entry.Attribute("engine"));
            string path = Child(original, (string)entry.Attribute("source"));
            FileStream source;
            if (!inputs.TryGetValue(path, out source)) inputs.Add(path, source = File.OpenRead(path));
            long start = (long)entry.Attribute("start");
#if RNC_STANDALONE
            if (ModelCopy(entry) && Named(entry))
            {
                var batch = entry.Annotation<ModelBatch>() ?? new ModelBatch();
                start = batch.Get(original).Position(entry, (long)entry.Attribute("length"));
            }
#endif
            CopyVerified(output, entry, source, start, path, buffer);
        }

        static void CopyVerified(Stream output, XElement entry, Stream source, long start, string path, byte[] buffer)
        {
            long count = (long)entry.Attribute("length");
            if (start < 0 || count < 0 || count > source.Length - start)
                throw new InvalidDataException("Incomplete original: " + path);
            source.Position = start;
            using (var hash = SHA256.Create())
            {
                while (count > 0)
                {
                    int read = source.Read(buffer, 0, (int)Math.Min(count, buffer.Length));
                    if (read == 0) throw new EndOfStreamException(path);
                    hash.TransformBlock(buffer, 0, read, buffer, 0);
                    output.Write(buffer, 0, read);
                    count -= read;
                }
                hash.TransformFinalBlock(buffer, 0, 0);
                if (Hex(hash.Hash) != (string)entry.Attribute("sha256"))
                    throw new InvalidDataException("The selected original game data differs for " + path + ".");
            }
        }

        static void Pad(FileStream output, long count)
        {
            if (count < 0) throw new InvalidDataException("Invalid IMG alignment.");
            output.SetLength(checked(output.Position + count));
            output.Position = output.Length;
        }

        static void Publish(string prepared, string target)
        {
            if (File.Exists(target)) File.Replace(prepared, target, null);
            else File.Move(prepared, target);
        }

        static bool BuildImage(string root, string folder, XElement image, string target, Func<string, string> basePath,
                               Dictionary<string, FileStream> inputs, byte[] buffer, string partScope)
        {
            string assetPath = (string)image.Attribute("assets");
            var rows = image.Elements("entry").ToList();
            var present = new HashSet<string>(rows.Select(e => (string)e.Attribute("name")), Names);
            var dirs = partScope == null ? new[]{assetPath} : rows.Select(r => (string)r.Attribute("directory")).Where(d => d != null).Distinct(Names).ToArray();
            // Look up loose members from one checked directory listing. Most
            // cutscenes are ranges in the same original IMG, with no loose file.
            var loose = new Dictionary<string, string>(Names);
            foreach (string dir in dirs)
            {
                string input = Path.GetDirectoryName(Child(partScope ?? folder,dir+"/member.dff"));
                if (!Directory.Exists(input)) continue;
                foreach (var member in new DirectoryInfo(input).EnumerateFiles().OrderBy(f => f.Name, Names))
                {
                    string extra = member.Name;
                    if (!ImageTypes.Contains(member.Extension) && !present.Contains(extra)) continue;
                    if ((member.Attributes & FileAttributes.ReparsePoint) != 0)
                        throw new InvalidDataException("Linked asset path: " + member.FullName);
                    loose[dir + "/" + extra] = member.FullName;
                    if (present.Add(extra))
                    {
                        var entry = new XElement("entry",new XAttribute("name",extra),new XAttribute("order",rows.Count));
                        if (partScope != null) entry.SetAttributeValue("directory",dir);
                        rows.Add(entry);
                    }
                }
            }
            Func<XElement,string> sourceFile = row => {
                string dir = partScope == null ? assetPath : (string)row.Attribute("directory");
                string path;
                return dir != null && loose.TryGetValue(dir + "/" + (string)row.Attribute("name"), out path) ? path : null;
            };
            string cache = Path.Combine(root, ".cache", "mod-archives");
            Directory.CreateDirectory(cache);
            string stamp, signature;
            var originals = new HashSet<string>(Names);
            var checkedSources = new HashSet<string>(Names);
#if RNC_STANDALONE
            using (var hash = new SHA256Cng())
#else
            using (var hash = SHA256.Create())
#endif
            using (var fingerprint = new MemoryStream())
            using (var writer = new BinaryWriter(fingerprint))
            {
                stamp = Path.Combine(cache, Hex(hash.ComputeHash(Encoding.UTF8.GetBytes(target))) + ".txt");
                writer.Write(image.ToString(SaveOptions.DisableFormatting));
                foreach (var row in rows)
                {
                    string name = (string)row.Attribute("name");
                    if (String.IsNullOrEmpty(name) || name.Length > 23 || name.Any(c => c < 32 || c >= 127) ||
                        Path.GetFileName(name) != name || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 ||
                        ((partScope == null || row.Attribute("directory") != null) && !AssetTypes.Contains(Path.GetExtension(name))))
                        throw new InvalidDataException("Invalid IMG name: " + name);
                    string file = sourceFile(row);
                    writer.Write(name);
                    if (file != null)
                    {
                        using (var stream = File.OpenRead(file)) writer.Write(hash.ComputeHash(stream));
                    }
                    else
                    {
                        string relative = (string)row.Attribute("source");
                        if (relative == null) throw new FileNotFoundException("Missing loose mod asset: " + name);
                        string engine = (string)row.Attribute("engine");
                        if (!checkedSources.Add(engine + "|" + relative)) continue;
                        string src = Child(basePath(engine), relative);
                        if (originals.Add(src))
                        {
                            var info = new FileInfo(src);
                            writer.Write(info.Length);
                            writer.Write(info.LastWriteTimeUtc.Ticks);
                        }
                    }
                }
                writer.Flush();
                signature = Hex(hash.ComputeHash(fingerprint.ToArray()));
            }
            string directory = Path.ChangeExtension(target, ".dir");
            if (File.Exists(target) && File.Exists(directory) && File.Exists(stamp) && File.ReadAllText(stamp) == signature) return false;
            string temp = target + ".import-" + Guid.NewGuid().ToString("N");
            try
            {
                using (var img = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                using (var dir = new BinaryWriter(File.Open(temp + ".dir", FileMode.CreateNew, FileAccess.Write)))
                {
                    foreach (var row in rows)
                    {
                        string name = (string)row.Attribute("name");
                        Pad(img, (long?)row.Attribute("gap") ?? 0);
                        uint offset = checked((uint)(img.Position / Sector));
                        string file = sourceFile(row);
                        if (file != null) { using (var stream = File.OpenRead(file)) stream.CopyTo(img); }
                        else
                        {
                            Original(img, row, basePath, inputs, buffer);
                            if (row.Attribute("tail") != null)
                            {
                                byte[] tail = Unhex((string)row.Attribute("tail"));
                                img.Write(tail, 0, tail.Length);
                            }
                        }
                        Pad(img, (Sector - img.Position % Sector) % Sector);
                        dir.BaseStream.Position = checked((long)(int)row.Attribute("order") * 32);
                        dir.Write(offset);
                        dir.Write(checked((uint)(img.Position / Sector) - offset));
                        byte[] field = row.Attribute("field") == null ? Encoding.ASCII.GetBytes(name.PadRight(24, '\0')) : Unhex((string)row.Attribute("field"));
                        if (field.Length != 24) throw new InvalidDataException("Invalid IMG directory name field.");
                        dir.Write(field);
                    }
                    Pad(img, (long?)image.Attribute("trailing") ?? 0);
                }
                // A failed/interrupted pair replacement must rebuild on the next launch.
                File.Delete(stamp);
                Publish(temp, target);
                Publish(temp + ".dir", directory);
                File.WriteAllText(stamp, signature);
                return true;
            }
            finally { File.Delete(temp); File.Delete(temp + ".dir"); }
        }

        public static bool Restore(string root, string folder, XElement file, Func<string, string> basePath, string imageTarget = null, string partScope = null)
        {
            for (var parent = new DirectoryInfo(folder); !Names.Equals(parent.FullName, root); parent = parent.Parent)
                if (parent.Parent == null || (parent.Attributes & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("Mod folder is outside the collection asset contract: " + folder);
            string target = imageTarget ?? Child(folder, (string)file.Attribute("path"));
            bool image = file.Name == "image";
            if (!image && File.Exists(target)) return false;
            Directory.CreateDirectory(Path.GetDirectoryName(target));
            string key;
            using (var hash = SHA256.Create()) key = Hex(hash.ComputeHash(Encoding.UTF8.GetBytes(target.ToUpperInvariant())));
            using (var mutex = new Mutex(false, "GtaCollectionAsset-" + key))
            {
                try { mutex.WaitOne(); } catch (AbandonedMutexException) { }
                var inputs = new Dictionary<string, FileStream>(Names);
                string temp = target + ".import-" + Guid.NewGuid().ToString("N");
                try
                {
                    var buffer = new byte[128 * 1024];
                    if (image) return BuildImage(root, folder, file, target, basePath, inputs, buffer, partScope);
                    if (File.Exists(target)) return false;
                    using (var output = File.Open(temp, FileMode.CreateNew, FileAccess.Write))
                        Original(output, file.Element("copy"), basePath, inputs, buffer);
                    File.Move(temp, target);
                    return true;
                }
                finally
                {
                    foreach (var source in inputs.Values) source.Dispose();
                    File.Delete(temp);
                    mutex.ReleaseMutex();
                }
            }
        }
    }
}
