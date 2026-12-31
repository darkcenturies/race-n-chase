// Verified staging for fresh installs and updates. Sidecars establish consistency, not publisher identity.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Xml;
using System.Xml.Linq;

namespace RaceNChase.Updater
{
    public sealed class Plan
    {
        public string Summary { get; internal set; }
        public string[] Warnings { get; internal set; }
        public string PackageHash { get; internal set; }
        public string PlayerHash { get; internal set; }
        public string CurrentPlayerHash { get; internal set; }
        public int FileCount { get; internal set; }
        public long RequiredBytes { get; internal set; }
        internal string Source, Zip, LayoutHash, InventoryHash, RetiredTuning, CurrentPlayer;
        internal string Basis, Target;
        internal HashSet<string> Reused;
        internal Dictionary<string,string> Personal;
        internal HashSet<string> UserFiles;
        internal Plan() {}
    }

    public static class UpdateEngine
    {
        internal const string Player = "rnc.exe", LegacyPlayer = "re3.exe";
        internal const string Control = "race-n-chase.ini";
        internal const string Dynamics = "modloader/Vehicle Dynamics/VehicleDynamics.ini";
        const string Layout = "engine/layout.gz";
        static string InstalledLayout(string root)
        {
            string path = Path.Combine(root, Layout);
            return Local(File.Exists(path) ? path : Path.Combine(root, "modloader/.data/layout.gz"));
        }
        const string Recipes = "engine/recipes.gz";
        const string Held = "7c11b4f279aeba6b7aa6d2ade5625a04d90ac3bb6322f37087cf8008892d65ca";
        static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);
        static readonly Regex Device = new Regex(@"^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|COM[1-9¹²³]|LPT[1-9¹²³]) *(?:\.|$)",
            RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
        static readonly char[] Invalid = Path.GetInvalidFileNameChars();

        static void Check(bool ok, string error)
        {
            if (!ok) throw new InvalidDataException(error);
        }

        static string PackagePlayer(Dictionary<string,string> files)
        {
            Check(files.ContainsKey(Player) ^ files.ContainsKey(LegacyPlayer),
                "Expected exactly one game executable in the release inventory.");
            return files.ContainsKey(Player) ? Player : LegacyPlayer;
        }

        static string InstalledPlayer(string root)
        {
            bool current = File.Exists(Path.Combine(root, Player));
            bool legacy = File.Exists(Path.Combine(root, LegacyPlayer));
            Check(current ^ legacy, "The Open Beta folder must contain exactly one game executable (rnc.exe or re3.exe).");
            return current ? Player : LegacyPlayer;
        }

        internal static string Relative(string name)
        {
            Check(!String.IsNullOrEmpty(name) && name.Length < 240 &&
                name.Split('/').All(p => p.Length != 0 && p.Trim() == p && !p.EndsWith(".") &&
                    p.IndexOfAny(Invalid) < 0 && !Device.IsMatch(p) && p.IndexOf('~') < 0),
                "Unsupported or unsafe relative path: " + name);
            return name;
        }

        static void Plain(string path)
        {
            Check((File.GetAttributes(path) & FileAttributes.ReparsePoint) == 0,
                "Update from a local folder without links or junctions: " + path);
        }

        internal static string Local(string path)
        {
            Check(!String.IsNullOrWhiteSpace(path) && Regex.IsMatch(path, @"^[A-Za-z]:[\\/]") &&
                path.IndexOf(':', 2) < 0, "Choose an absolute path on a local drive.");
            path = Path.GetFullPath(path).TrimEnd('\\');
            Check(path.Length > 3 && new DriveInfo(path.Substring(0, 3)).DriveType != DriveType.Network,
                "Choose a local folder below the drive root.");
            for (string p = path; p != null; p = Path.GetDirectoryName(p)) Plain(p);
            return path;
        }

        internal static string Hash(Stream stream)
        {
            using (var h = SHA256.Create())
                return BitConverter.ToString(h.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
        }

        internal static string Digest(string path)
        {
            using (var f = File.OpenRead(Local(path))) return Hash(f);
        }

        internal const string Inventory = "engine/manifest.json";

        internal static bool MatchesInventory(string installed, string expected)
        {
            string path = Path.Combine(Local(installed), Inventory);
            return File.Exists(path) && Names.Equals(Digest(path), expected) && MatchesRelease(installed, path);
        }

        internal static void CompleteInventory(string path, string expected)
        {
            Check(Names.Equals(Digest(path), expected), "Incorrect package inventory digest.");
            var files = Manifest(path);
            Check(!files.ContainsKey(Inventory), "The package inventory cannot list itself.");
            files.Add(Inventory, expected);
            var serializer = new JavaScriptSerializer { MaxJsonLength = 16 * 1024 * 1024 };
            File.WriteAllText(path, serializer.Serialize(files));
        }

        internal static bool MatchesRelease(string installed, string manifest)
        {
            string root = Local(installed);
            Idle(root);
            var files = Manifest(manifest);
            if (PackagePlayer(files) != InstalledPlayer(root)) return false;
            foreach (string key in Required) Check(files.ContainsKey(key), "Incomplete release. Missing " + key);
            Check(!Holds().Overlaps(files.Values), "A component is on security hold. Do not install this release.");
            // A repack may change assets without replacing the player. Compare
            // shipped files while allowing local controls and generated shortcuts.
            foreach (var file in files)
            {
                if (Names.Equals(file.Key, Control) || file.Key.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase)) continue;
                string path = Path.Combine(root, file.Key);
                if (!File.Exists(path)) return false;
                if (!Names.Equals(file.Key, Dynamics) && !Names.Equals(Digest(path), file.Value)) return false;
            }
            // Matching an obsolete archive must not report a healthy installation.
            using (var layout = File.OpenRead(Local(Path.Combine(root, Layout))))
            using (var recipes = File.OpenRead(Local(Path.Combine(root, Recipes))))
                VerifyLayout(Document(layout, "layout"), Document(recipes, "assets"), files);
            return true;
        }

        internal static void CheckArchive(string digest)
        {
            Check(!Holds().Contains(digest), "A release is on security hold. Do not install this release.");
        }

        static HashSet<string> Holds()
        {
            var held = new HashSet<string>(Names) { Held };
            var file = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                @"Race-n-Chase\held-players.txt");
            try { held.UnionWith(File.ReadAllLines(file).Select(v => v.Trim())); }
            catch (FileNotFoundException) {}
            catch (DirectoryNotFoundException) {}
            return held;
        }

        static void Idle(string source)
        {
            foreach (string player in new[] { Player, LegacyPlayer })
            foreach (var task in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(player)))
            using (task)
            {
                try
                {
                    if (task.HasExited) continue;
                    var module = task.MainModule;
                    if (module == null || Names.Equals(Path.GetDirectoryName(module.FileName), source))
                        throw new IOException("Close the game before updating.");
                }
                catch (InvalidOperationException) { if (!task.HasExited) throw; }
                catch (System.ComponentModel.Win32Exception)
                {
                    if (!task.HasExited) throw new IOException("Close " + player + " so the updater can verify the game is idle.");
                }
            }
        }

        static string ReadText(string path, int limit)
        {
            using (var file = File.OpenRead(Local(path)))
            using (var reader = new StreamReader(file, Utf8))
            {
                Check(file.Length <= limit, "Unexpectedly large settings or manifest file.");
                return reader.ReadToEnd();
            }
        }

        // The build emits a flat JSON object, one path and digest per member. Match
        // members individually to detect duplicate names before a parser folds them.
        internal static Dictionary<string,string> Manifest(string path)
        {
            return ParseManifest(ReadText(path, 16 * 1024 * 1024));
        }

        internal static Dictionary<string,string> ParseManifest(string body)
        {
            body = body.Trim();
            var items = new Dictionary<string,string>(Names);
            var pair = new Regex("\\G\\s*(\"(?:[^\"\\\\\\x00-\\x1f]|\\\\.)*\")\\s*:\\s*\"([a-fA-F0-9]{64})\"\\s*([,}])");
            var decoder = new JavaScriptSerializer();
            int pos = 1;
            Check(body.StartsWith("{") && body.EndsWith("}"), "Invalid release manifest.");
            while (pos < body.Length)
            {
                Match m = pair.Match(body, pos);
                Check(m.Success && m.Groups[1].Length <= 1450, "Invalid release manifest entry.");
                pos += m.Length;
                Check((m.Groups[3].Value == "}") == (pos == body.Length), "Invalid release manifest end.");
                string name = Relative(decoder.Deserialize<string>(m.Groups[1].Value));
                Check(!items.ContainsKey(name), "Duplicate manifest entry: " + name);
                Check(!name.EndsWith(".xml", StringComparison.OrdinalIgnoreCase),
                    "This release contains obsolete loose XML files. Choose a newer Open Beta release.");
                Check(!name.StartsWith("modloader/.data/", StringComparison.OrdinalIgnoreCase) &&
                    !name.EndsWith(".patch", StringComparison.OrdinalIgnoreCase) &&
                    !name.EndsWith(".scmpatch", StringComparison.OrdinalIgnoreCase), "Obsolete release file: " + name);
                items.Add(name, m.Groups[2].Value.ToLowerInvariant());
            }
            return items;
        }

        static XElement Document(Stream input, string root)
        {
            var options = new XmlReaderSettings { DtdProcessing = DtdProcessing.Prohibit,
                XmlResolver = null, MaxCharactersInDocument = 32 * 1024 * 1024 };
            using (var raw = new GZipStream(input, CompressionMode.Decompress))
            using (var reader = XmlReader.Create(raw, options))
            {
                XElement xml = XDocument.Load(reader).Root;
                Check(xml.Name == root, "Unexpected release layout.");
                return xml;
            }
        }

        static string LinkMode(string key)
        {
            return Names.Equals(key, "GTA III Beta.lnk") ? "--story" :
                Names.Equals(key, "Race'n'Chase.lnk") ? "--stock" : "--demo";
        }

        static bool LinkField(byte[] data, ref int pos, string field, StringComparison comparison = StringComparison.Ordinal)
        {
            if (pos + 2 + field.Length * 2 > data.Length || BitConverter.ToUInt16(data, pos) != field.Length ||
                !String.Equals(Encoding.Unicode.GetString(data, pos + 2, field.Length * 2), field, comparison))
                return false;
            pos += 2 + field.Length * 2;
            return true;
        }

        // FirstLaunch on older builds saved the two shortcuts with an absolute
        // icon path. Recognize that local form without asking the shell to
        // resolve a link. Leave user-defined profiles, icons and targets alone.
        static bool ResolvedBetaLink(string path, string key, string root, string digest)
        {
            if (!Names.Equals(key, "GTA III Beta.lnk") && !Names.Equals(key, "Demo.lnk")) return false;
            byte[] data;
            using (var file = File.OpenRead(Local(path)))
            {
                if (file.Length < 84 || file.Length >= 8192 || Hash(file) != digest) return false;
                file.Position = 0;
                using (var reader = new BinaryReader(file)) data = reader.ReadBytes((int)file.Length);
            }
            int flags = BitConverter.ToInt32(data, 20);
            if (BitConverter.ToInt32(data, 0) != 76 || (flags & ~0x4010) != 0xEB ||
                BitConverter.ToInt32(data, 56) != 0 || BitConverter.ToInt32(data, 60) != 1 ||
                BitConverter.ToUInt16(data, 64) != 0) return false;
            int pos = 78 + BitConverter.ToUInt16(data, 76);
            if (pos + 4 > data.Length) return false;
            int info = BitConverter.ToInt32(data, pos);
            if (info < 28 || info > data.Length - pos) return false;
            pos += info;
            return LinkField(data, ref pos, @".\" + LegacyPlayer, StringComparison.OrdinalIgnoreCase) &&
                ((flags & 0x10) == 0 || LinkField(data, ref pos, root, StringComparison.OrdinalIgnoreCase)) &&
                LinkField(data, ref pos, LinkMode(key)) &&
                LinkField(data, ref pos, Path.Combine(root, LegacyPlayer), StringComparison.OrdinalIgnoreCase);
        }

        static void VerifyLink(ZipArchiveEntry entry, string player)
        {
            Check(entry.Length >= 84 && entry.Length < 8192, "Unexpected shortcut size.");
            using (var reader = new BinaryReader(entry.Open()))
            {
                byte[] b = reader.ReadBytes((int)entry.Length);
                int pos = 78 + BitConverter.ToUInt16(b, 76);
                string mode = LinkMode(entry.FullName);
                bool beta = player == Player && mode != "--stock";
                string target = @".\" + player;
                Check(BitConverter.ToInt32(b, 0) == 76 && BitConverter.ToInt32(b, 20) == (beta ? 0xE9 : 0xA9) &&
                    BitConverter.ToInt32(b, 56) == (beta ? 1 : 0),
                    "Expected a portable game shortcut.");
                foreach (string field in beta ? new[] { target, mode, target } : new[] { target, mode })
                    Check(LinkField(b, ref pos, field), "The game shortcut points to an unexpected program or profile.");
                Check(pos + 4 == b.Length && BitConverter.ToUInt32(b, pos) == 0, "Unexpected shortcut extension.");
            }
        }

        static readonly string EmptyHash = Hash(Stream.Null);
        static readonly HashSet<string> SettingsAndNotes = new HashSet<string>(
            ".ini .txt .md .json .log .toml .yaml .yml .nfo .url .html .pdf".Split(' '), Names);

        static void VerifyModFolders(XElement map, Dictionary<string,string> files, HashSet<string> providers)
        {
            // Only inspect the release. A player's own add-ons and an older source
            // installation may legitimately contain editable XML and settings.
            var expected = new HashSet<string>(Names);
            foreach (var mod in map.Elements("mod"))
            {
                var name = Relative((string)mod.Attribute("name"));
                Check(!name.Contains("/") && !name.StartsWith(".") && expected.Add(name),
                    "Invalid or duplicate release mod folder: " + name);
            }
            var implemented = new HashSet<string>(Names);
            foreach (var file in files)
            {
                string path = file.Key;
                if (!path.StartsWith("modloader/", StringComparison.OrdinalIgnoreCase)) continue;
                string[] parts = path.Split('/');
                string extension = Path.GetExtension(path);
                if (Names.Equals(extension, ".asi"))
                    Check(providers.Contains(path) && !Names.Equals(file.Value, EmptyHash),
                        "Unregistered or empty mod provider: " + path);
                if (parts.Length < 3 || Names.Equals(parts[1], ".data")) continue;
                expected.Add(parts[1]);
                if (Names.Equals(file.Value, EmptyHash) || SettingsAndNotes.Contains(extension)) continue;
                // Game handling and particle tables are .cfg assets, unlike mod settings.
                if (Names.Equals(extension, ".cfg") &&
                    !path.EndsWith("/data/handling.cfg", StringComparison.OrdinalIgnoreCase) &&
                    !path.EndsWith("/data/particle.cfg", StringComparison.OrdinalIgnoreCase)) continue;
                implemented.Add(parts[1]);
            }
            foreach (var name in expected)
                Check(implemented.Contains(name), "Missing mod implementation: " + name);
        }

        static void VerifyLayout(XElement map, XElement recipes, Dictionary<string,string> files)
        {
            Action<string,string> match = (key, digest) => {
                string value;
                Check(files.TryGetValue(Relative(key), out value) && Names.Equals(value, digest),
                    "Files from different releases were mixed: " + key);
            };
            // Older player packages predate the target attribute.
            Check(map.Attribute("target") == null || (string)map.Attribute("target") == "player",
                "This package is not a player build.");
            match(PackagePlayer(files), (string)map.Attribute("player"));
            match("engine/Flac.dll", (string)map.Attribute("decoder"));
            if (map.Attribute("symbols") != null || files.ContainsKey("re3.pdb") || files.ContainsKey("cleo_redux64.asi"))
            {
                match("re3.pdb", (string)map.Attribute("symbols"));
                Check(files.ContainsKey("cleo_redux64.asi") && files.ContainsKey("bass64.dll"),
                    "The matching CLEO runtime is incomplete.");
            }
            var providers = new HashSet<string>(Names);
            var nativeIds = new HashSet<string>(Names);
            var registrations = new HashSet<string>(Names);
            foreach (var row in map.Elements())
            {
                string kind = row.Name.LocalName;
                if (kind == "mod") continue;
                string path = Relative((string)row.Attribute("path"));
                string digest = (string)row.Attribute("sha");
                if (kind == "file")
                {
                    string source = (string)row.Attribute("src");
                    match(source, digest);
                    // Legacy providers can mount through a .val target.
                    if (Names.Equals(Path.GetExtension(source), ".asi")) providers.Add(source);
                }
                else if (kind == "native")
                {
                    string id = (string)row.Attribute("id") ?? "";
                    Check(path.StartsWith("modloader/", StringComparison.OrdinalIgnoreCase) &&
                        path.Split('/').Length >= 3 && Names.Equals(Path.GetExtension(path), ".asi") &&
                        Regex.IsMatch(id, @"^[a-z0-9][a-z0-9-]{0,62}\z") && nativeIds.Add(id) && providers.Add(path),
                        "Invalid or duplicate native mod provider: " + path);
                    match(path, digest);
                }
                else if (kind == "metadata")
                {
                    Check(registrations.Add(path) && new[] { "mod.xml", "collection-pack.xml",
                        "bundled-mods.xml", "original-files.xml", "story.scmpatch" }.Contains(Path.GetFileName(path), Names),
                        "Invalid embedded mod registration: " + path);
                    using (var bytes = new MemoryStream(Convert.FromBase64String(row.Value)))
                        Check(bytes.Length > 0 && Names.Equals(Hash(bytes), digest), "Invalid embedded mod registration.");
                }
                else Check(kind == "directory", "This release needs a newer updater.");
            }
            Check(nativeIds.Count > 0, "This release is missing bundled native mod providers.");
            VerifyModFolders(map, files, providers);
            Check(!recipes.Descendants("patch").Any(), "Obsolete asset recipe.");
            if (recipes.Descendants("literal").Any())
                Check(recipes.Elements("library").Count() == 1 &&
                    (string)recipes.Element("library").Attribute("path") == "engine/import.bin", "Missing engine import data.");
            foreach (var row in recipes.Descendants())
            {
                var path = (string)row.Attribute("path");
                if (path != null) Relative(path);
                if (row.Attribute("source") != null) Relative((string)row.Attribute("source"));
                if (row.Name == "flac" || row.Name == "sample" || row.Name == "library") match(path, (string)row.Attribute("sha"));
            }
        }

        static HashSet<string> Bundled(XElement xml)
        {
            var folders = new HashSet<string>(xml.Elements("mod").Select(x => (string)x.Attribute("name")), Names);
            foreach (var node in xml.Elements("file").Concat(xml.Elements("native")))
            {
                string path = Relative((string)(node.Attribute("src") ?? node.Attribute("path")));
                if (path.StartsWith("modloader/", StringComparison.OrdinalIgnoreCase))
                    folders.Add(path.Split('/')[1]);
            }
            return folders;
        }

        // Never assemble a second playable directory. Packages may only use
        // engine, modloader and cleo below the root, leaving this path private.
        const string DetachedPlayer = ".player/pending.exe";
        static string Stored(string key)
        {
            return Names.Equals(key, Player) || Names.Equals(key, LegacyPlayer) ? DetachedPlayer : key;
        }

        static bool NeedsStaging(string key, string hash, Dictionary<string,string> previous)
        {
            // Controls and shortcuts can be customized or absent locally.
            string original;
            return previous == null || Names.Equals(key, Inventory) || Names.Equals(key, Control) ||
                key.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase) ||
                !previous.TryGetValue(key, out original) || original != hash;
        }

        static void Transfer(ZipArchiveEntry member, string expected, string stage)
        {
            string target = stage == null ? null : ManagedPath(stage, Stored(member.FullName));
            if (target != null) Directory.CreateDirectory(Path.GetDirectoryName(target));
            using (var input = member.Open())
            using (var output = target == null ? Stream.Null : new FileStream(target, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            using (var hash = SHA256.Create())
            {
                long left = member.Length;
                byte[] buffer = new byte[65536];
                int read;
                while ((read = input.Read(buffer, 0, buffer.Length)) != 0)
                {
                    left -= read;
                    Check(left >= 0, "Invalid release file length.");
                    hash.TransformBlock(buffer, 0, read, buffer, 0);
                    output.Write(buffer, 0, read);
                }
                hash.TransformFinalBlock(buffer, 0, 0);
                Check(left == 0 && Names.Equals(BitConverter.ToString(hash.Hash).Replace("-", ""), expected),
                    "Release file did not match the manifest: " + member.FullName);
            }
        }

        static readonly string[] Required = { Control, "modloader.asi", "OpenAL32.dll",
            "libmpg123-0.dll", Layout, Recipes, "engine/Flac.dll", "engine/Beta-defaults.ini",
            "GTA III Beta.lnk" };

        static XElement Package(Plan plan, string stage, Action<string,int> progress,
            out Dictionary<string,string> files, Dictionary<string,string> previous = null)
        {
            Check(Names.Equals(Path.GetExtension(plan.Zip), ".zip"), "Select a Race'n'Chase release ZIP.");
            string checksum = ReadText(plan.Zip + ".sha256", 2048).Trim();
            files = Manifest(Path.ChangeExtension(plan.Zip, ".manifest.json"));
            string player = PackagePlayer(files);
            var held = Holds();
            Check(!held.Overlaps(files.Values), "A component is on security hold. Do not install this release.");
            foreach (string key in Required) Check(files.ContainsKey(key), "Incomplete release. Missing " + key);
            Check(files.ContainsKey("Demo.lnk") ^ files.ContainsKey("GTA III Beta Demo.lnk"),
                "Expected one Demo shortcut.");
            using (var source = File.OpenRead(Local(plan.Zip)))
            {
                progress("Checking the release checksum", 3);
                string zipHash = Hash(source);
                Check(!held.Contains(zipHash) && (Names.Equals(checksum, zipHash) ||
                    Names.Equals(checksum, zipHash + "  " + Path.GetFileName(plan.Zip))),
                    "The ZIP does not match the release checksum.");
                Check(plan.PackageHash == null || plan.PackageHash == zipHash, "The ZIP changed. Review it again.");
                plan.PackageHash = zipHash;
                source.Position = 0;
                using (var archive = new ZipArchive(source, ZipArchiveMode.Read))
                {
                    Check(files.Count <= 50000 && (plan.Basis != null || archive.Entries.Count == files.Count),
                        "ZIP and manifest file counts differ.");
                    var found = new Dictionary<string,ZipArchiveEntry>(Names);
                    long bytes = 0, stagedBytes = 0;
                    foreach (var e in archive.Entries)
                    {
                        string key = Relative(e.FullName);
                        Check(!found.ContainsKey(key) && files.ContainsKey(key), "Unexpected or duplicate entry: " + key);
                        Check((e.ExternalAttributes & (int)FileAttributes.ReparsePoint) == 0 &&
                            ((e.ExternalAttributes >> 16) & 0xF000) != 0xA000, "Linked ZIP entries are unsupported.");
                        Check(e.Length >= 0 && e.Length <= 2L << 30 && (bytes += e.Length) <= 16L << 30, "Package is too large.");
                        if (key.Contains("/"))
                            Check(key.StartsWith("modloader/") || key.StartsWith("engine/") || key.StartsWith("cleo/"), "Unrecognized package folder: " + key);
                        else Check(Names.Equals(key, player) || Required.Contains(key, Names) || new [] { "re3.pdb", "cleo_redux64.asi",
                            "bass64.dll", "credits.txt", "Read Me.txt", "Demo.lnk", "GTA III Beta Demo.lnk",
                            "Race'n'Chase.lnk" }.Contains(key, Names),
                            "Unrecognized release file: " + key);
                        Check(!key.EndsWith(".hpm", StringComparison.OrdinalIgnoreCase),
                            "Unrecognized release file: " + key);
                        if (key.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
                            Check(Names.Equals(key, player), "Unexpected additional player.");
                        if (NeedsStaging(key, files[key], previous)) stagedBytes += e.Length;
                        found.Add(key, e);
                    }
                    if (plan.Basis != null)
                    {
                        // Only the online changed-file route can omit entries. Bind both
                        // inventories again at install, including files untouched by this update.
                        Check(found.ContainsKey(Inventory) && found.ContainsKey(Layout) && found.ContainsKey(Recipes) &&
                            Names.Equals(files[Inventory], plan.Target), "Missing or unexpected target inventory.");
                        var old = InventoryFiles(plan.Source, plan.Basis);
                        var reuse = new HashSet<string>(files.Keys.Except(found.Keys, Names), Names);
                        foreach (var key in reuse)
                        {
                            string expected;
                            Check(player == plan.CurrentPlayer || !key.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase),
                                "Player changes require updated game shortcuts.");
                            Check(old.TryGetValue(key, out expected) && expected == files[key],
                                "Missing changed file: " + key);
                            string local = Local(Path.Combine(plan.Source, key));
                            Check(File.Exists(local) && (Names.Equals(key, Control) || Names.Equals(key, Dynamics) ||
                                key.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase) || Digest(local) == expected),
                                "Local file changed: " + key);
                        }
                        plan.Reused = reuse;
                    }
                    if (stage != null)
                        Check(new DriveInfo(stage.Substring(0, 3)).AvailableFreeSpace > stagedBytes + 67108864,
                            "There is not enough free space to prepare the installation.");
                    int done = 0, last = -1;
                    foreach (var pair in found)
                    {
                        // Hash every member, including those already present on disk.
                        string hash = files[pair.Key];
                        Transfer(pair.Value, hash, NeedsStaging(pair.Key, hash, previous) ? stage : null);
                        done++;
                        int percent = 9 + 60 * done / found.Count;
                        if (percent == last) continue;
                        last = percent;
                        progress(stage == null ? "Verifying the engine and mod pack" : "Preparing the engine and mod pack", percent);
                    }
                    progress("Checking profiles and dependencies", 70);
                    foreach (var pair in found.Where(p => p.Key.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase)))
                        VerifyLink(pair.Value, player);
                    XElement map;
                    using (var stream = found[Layout].Open()) map = Document(stream, "layout");
                    using (var stream = found[Recipes].Open()) VerifyLayout(map, Document(stream, "assets"), files);
                    plan.PlayerHash = files[player];
                    files.TryGetValue(Inventory, out plan.InventoryHash);
                    plan.FileCount = files.Count;
                    if (stage == null) plan.RequiredBytes = bytes;
                    return map;
                }
            }
        }

        static IEnumerable<string> Paths(string root, string folder, bool skipCaches = false, bool includeFolders = false)
        {
            var path = Path.Combine(root, folder);
            if (!Directory.Exists(path)) yield break;
            Plain(path);
            foreach (string item in Directory.EnumerateFileSystemEntries(path))
            {
                Plain(item);
                string name = Relative((folder.Length == 0 ? "" : folder + "/") + Path.GetFileName(item));
                if (!Directory.Exists(item)) yield return name;
                else if (!skipCaches || !Names.Equals(Path.GetFileName(item), "dxvk-cache"))
                {
                    if (includeFolders) yield return name + "/";
                    foreach (string file in Paths(root, name, skipCaches, includeFolders)) yield return file;
                }
            }
        }

        static readonly HashSet<string> DataExtensions = new HashSet<string>(
            ".dff .txd .col .ide .ipl .dat .dir .img .ifp .gxt .cut .zon .zom .cfg .ini .txt .json .xml .csv .fxp .fxt .scm .wav .mp3 .ogg .flac .bmp .png .jpg .dds .rwmodel .rwtexture .patch .scmpatch".Split(' '), Names);

        static Dictionary<string,string> Personal(Plan plan, XElement before, XElement after,
            Dictionary<string,string> files, List<string> warnings)
        {
            string root = plan.Source;
            var result = new Dictionary<string,string>(Names);
            Action<string> keep = key => {
                if (files.ContainsKey(key) && !Names.Equals(key, Control))
                {
                    warnings.Add("The release supplies " + key + ". Review your previous copy separately.");
                    return;
                }
                var file = Path.Combine(root, key);
                result.Add(key, Digest(file));
                if (Names.Equals(key, Control) || Names.Equals(key, Dynamics))
                    plan.RequiredBytes += new FileInfo(file).Length;
            };
            foreach (var key in new [] { Control, "re3.ini" })
                if (File.Exists(Path.Combine(root, key))) keep(key);
            plan.UserFiles = new HashSet<string>(Paths(root, "userfiles", true), Names);
            foreach (var key in plan.UserFiles)
            {
                string ext = Path.GetExtension(key);
                if (new [] { ".b", ".darkel", ".sav", ".set", ".ini", ".cfg", ".txt", ".json", ".dat", ".rep",
                    ".jpg", ".jpeg", ".png", ".bmp" }.Contains(ext, Names)) keep(key);
                else if (!Names.Equals(ext, ".log")) warnings.Add("Review this user file separately: " + key);
            }
            var oldFolders = Bundled(before);
            var reserved = Bundled(after);
            foreach (string path in files.Keys.Where(k => k.StartsWith("modloader/"))) reserved.Add(path.Split('/')[1]);
            reserved.UnionWith(new [] { "GTA 2000", "GTA III Beta", "GTA III Beta Story", "shared", "Oicho-Kabu Casino" });
            string mods = Path.Combine(root, "modloader");
            string tuning = Path.Combine(root, Dynamics);
            if (File.Exists(tuning))
            {
                if (files.ContainsKey(Dynamics) && Digest(tuning) != files[Dynamics])
                    warnings.Add("Vehicle Dynamics settings differ. In-place updates keep your custom VehicleDynamics.ini.");
                else if (!files.ContainsKey(Dynamics) && oldFolders.Contains("Vehicle Dynamics"))
                {
                    // The old player registers a mod from the INI alone. Preserve
                    // edits outside modloader when the provider is retired.
                    string inventory = Path.Combine(root, Inventory);
                    string original;
                    if (!File.Exists(inventory) || !Manifest(Local(inventory)).TryGetValue(Dynamics, out original) ||
                        Digest(tuning) != original)
                    {
                        keep(Dynamics);
                        for (int i = 1; i <= 1000; i++)
                        {
                            string key = "userfiles/retired/VehicleDynamics" + (i == 1 ? "" : "-" + i) + ".ini";
                            string path = ManagedPath(root, key);
                            if (files.ContainsKey(key) || File.Exists(path) || Directory.Exists(path)) continue;
                            plan.RetiredTuning = key;
                            break;
                        }
                        Check(plan.RetiredTuning != null, "No free filename for your retired vehicle settings.");
                    }
                }
            }
            foreach (string dir in Directory.EnumerateDirectories(mods))
            {
                Plain(dir);
                string name = Path.GetFileName(dir);
                if (name.StartsWith(".")) continue;
                // Bundled folders follow the release inventory. Only personal mods need review.
                if (oldFolders.Contains(name)) continue;
                if (reserved.Contains(name))
                {
                    warnings.Add(name + " shares a folder with a bundled mod. Conflicting files will stop the update.");
                    continue;
                }
                var entries = Paths(root, "modloader/" + name).ToArray();
                if (entries.Any(k => !DataExtensions.Contains(Path.GetExtension(k))))
                    warnings.Add("Review " + name + " separately. It contains code or unsupported files.");
                else foreach (string path in entries) keep(path);
            }
            bool redux = files.ContainsKey("cleo_redux64.asi");
            foreach (string key in Paths(root, "cleo"))
            {
                string sub = key.Split('/')[1];
                if (sub.StartsWith(".") || Names.Equals(sub, "cleo_plugins") ||
                    Names.Equals(sub, "tsconfig.json") || Names.Equals(sub, "LICENSE.txt")) continue;
                if (redux && new [] { ".js", ".ts", ".fxt", ".txt", ".json" }.Contains(Path.GetExtension(key), Names))
                    keep(key);
                else warnings.Add("Review this CLEO file separately: " + key);
            }
            return result;
        }

        public static Plan Inspect(string installed, string zip, Action<string,int> progress)
        {
            progress = progress ?? delegate {};
            progress("Checking your existing installation", 0);
            return InspectChanges(installed, zip, progress, null, null);
        }

        internal static Plan InspectChanges(string installed, string zip, Action<string,int> progress,
                                            string basis, string target)
        {
            progress = progress ?? delegate {};
            var plan = new Plan { Source = Local(installed), Zip = Local(zip), Basis = basis, Target = target };
            Idle(plan.Source);
            string oldMap = InstalledLayout(plan.Source);
            plan.LayoutHash = Digest(oldMap);
            plan.CurrentPlayer = InstalledPlayer(plan.Source);
            plan.CurrentPlayerHash = Digest(Path.Combine(plan.Source, plan.CurrentPlayer));
            XElement before;
            using (var input = File.OpenRead(oldMap)) before = Document(input, "layout");
            Check(Names.Equals(plan.CurrentPlayerHash, (string)before.Attribute("player")),
                "The installed game and its mod layout do not match. Use a clean installation.");
            Dictionary<string,string> files;
            var after = Package(plan, null, progress, out files);
            progress("Reviewing save slots, mod choices and personal files", 74);
            var warnings = new List<string>();
            if (!files.ContainsKey("cleo_redux64.asi") && File.Exists(Path.Combine(plan.Source, "cleo_redux64.asi")))
                warnings.Add("This package lacks the installed CLEO runtime. It may be an older build.");
            plan.Personal = Personal(plan, before, after, files, warnings);
            Check(!Holds().Overlaps(plan.Personal.Values), "A personal file is on security hold.");
            plan.Warnings = warnings.ToArray();
            plan.Summary = String.Format("{0:N0} release files and {1:N0} personal files. Allow {2:N0} MB for staging.",
                plan.FileCount, plan.Personal.Count, Math.Ceiling(plan.RequiredBytes / 1048576.0));
            progress("Ready for review", 100);
            return plan;
        }

        static string Settings(string current, string template)
        {
            // Profile lists can contain bare mod IDs. Preserve the old sections verbatim,
            // including deliberately empty lists. Import only missing global defaults.
            string[] old = File.ReadAllLines(current, Utf8);
            string[] fresh = File.ReadAllLines(template, Utf8);
            int header = Array.FindIndex(fresh, l => l.TrimStart().StartsWith("["));
            int existing = Array.FindIndex(old, l => l.TrimStart().StartsWith("["));
            Check(header >= 0 && existing >= 0, "Invalid Race'n'Chase control file.");
            var lines = fresh.Take(header).Concat(old.Skip(existing)).ToList();
            int begin = -1;
            foreach (string line in fresh.Skip(header))
            {
                string text = line.Trim();
                if (text.StartsWith("["))
                {
                    begin = -1;
                    if (!new [] { "[Game]", "[Features]", "[Cutscenes]" }.Contains(text, Names)) continue;
                    begin = lines.FindIndex(l => Names.Equals(l.Trim(), text));
                    if (begin < 0) { lines.Add(""); begin = lines.Count; lines.Add(text); }
                }
                else if (begin >= 0 && !text.StartsWith(";") && text.IndexOf('=') > 0)
                {
                    string key = text.Split('=')[0].Trim();
                    int end = begin + 1;
                    while (end < lines.Count && !lines[end].TrimStart().StartsWith("[")) end++;
                    if (!lines.GetRange(begin + 1, end - begin - 1).Any(l => Names.Equals(l.Split('=')[0].Trim(), key)))
                        lines.Insert(begin + 1, line);
                }
            }
            return String.Join("\r\n", lines) + "\r\n";
        }

        // Match the standalone builder's Defender gate. Supply the staging path as data,
        // never as part of the command. Do not retry or continue on detection.
        static void Scan(string stage)
        {
            const string script = @"
$ErrorActionPreference = 'Stop'
function CheckProtection {
    $health = Get-MpComputerStatus
    if (!$health.AntivirusEnabled -or !$health.RealTimeProtectionEnabled) { throw 'Protection is disabled.' }
}
CheckProtection
$start = (Get-Date).AddSeconds(-1)
$path = $env:RNC_SCAN_DIRECTORY
& (Join-Path $env:ProgramFiles 'Windows Defender\MpCmdRun.exe') -Scan -ScanType 3 -File $path
if ($LASTEXITCODE -ne 0) { throw 'Scan failed.' }
CheckProtection
foreach ($hit in Get-MpThreatDetection) {
    if ($hit.InitialDetectionTime -ge $start -and ($hit.Resources -join ' ').IndexOf($path, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
        throw 'Threat detected.'
    }
}
exit 0";
            var start = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,
                @"WindowsPowerShell\v1.0\powershell.exe"), "-NoProfile -NonInteractive -Command " + script) {
                CreateNoWindow = true, UseShellExecute = false, WindowStyle = ProcessWindowStyle.Hidden,
                WorkingDirectory = Environment.SystemDirectory
            };
            start.EnvironmentVariables["RNC_SCAN_DIRECTORY"] = stage;
            using (var scan = Process.Start(start))
            {
                scan.WaitForExit();
                Check(scan.ExitCode == 0, "Microsoft Defender did not clear the files. Stop and review Protection History.");
            }
        }

        static void Unchanged(Plan plan)
        {
            Idle(plan.Source);
            Check(InstalledPlayer(plan.Source) == plan.CurrentPlayer &&
                Digest(Path.Combine(plan.Source, plan.CurrentPlayer)) == plan.CurrentPlayerHash &&
                Digest(InstalledLayout(plan.Source)) == plan.LayoutHash,
                "The installation changed. Review it again.");
            Check(plan.UserFiles.SetEquals(Paths(plan.Source, "userfiles", true)),
                "The list of saved games or user files changed. Review it again.");
            Check(plan.Personal.ContainsKey(Control) == File.Exists(Path.Combine(plan.Source, Control)),
                "Your settings changed. Review again.");
            foreach (var file in plan.Personal)
                Check(Digest(Path.Combine(plan.Source, file.Key)) == file.Value, "Your settings or saves changed. Review again.");
        }

        // Only a release digest obtained independently of the local folder may
        // authorize replacement or retirement of files from a previous build.
        internal static Dictionary<string,string> InventoryFiles(string root, string digest)
        {
            string path = Path.Combine(root, Inventory);
            Check(Names.Equals(Digest(path), digest), "The installed release inventory changed.");
            var files = Manifest(path);
            Check(Names.Equals(Digest(path), digest) && !files.ContainsKey(Inventory),
                "The release inventory changed during verification.");
            Check(!files.ContainsKey(DetachedPlayer), "Reserved updater path in release inventory.");
            files.Add(Inventory, digest);
            return files;
        }

        static string ManagedPath(string root, string key)
        {
            string path = Path.Combine(root, Relative(key));
            for (string p = Path.GetDirectoryName(path); !Names.Equals(p, root); p = Path.GetDirectoryName(p))
                if (Directory.Exists(p)) Plain(p);
            if (File.Exists(path) || Directory.Exists(path)) Plain(path);
            return path;
        }

        // Classic discovers cached mod.xml files independently of the current
        // package. Retire only the exact generated copies from the old player.
        static void RetireCachedProvider(Dictionary<string,string> previous, Dictionary<string,string> next,
                                         string backup, Stack<Action> undo, ref FileStream session, Plan plan)
        {
            const string provider = "modloader/PixelGFX/PixelGFX.asi";
            const string binary = "157ca87feff99446a0acad47a6ebdee6f3eee59344f009ecbae4be8f63ffa8b1";
            string version;
            bool graphics = previous.TryGetValue(provider, out version) && version == binary && !next.ContainsKey(provider);
            const string tuning = "74ae8d04f84fbe867352e5dc15e48a3561798b46e572f41f37ab5e59b6b775c8";
            bool dynamics = previous.TryGetValue(Dynamics, out version) && version == tuning && !next.ContainsKey(Dynamics);
            if (!graphics && !dynamics) return;
            string local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            if (String.IsNullOrEmpty(local)) return;
            string cache = Path.Combine(local, "Race-n-Chase", "Open Beta", "modloader");
            if (!Directory.Exists(cache)) return;
            cache = Local(cache);
            const string folder = "shared/PixelGFX/";
            const string registration = "d8758fc275084f420b8311ab3f71f53a82683289cdbad1b4d0a9a0222f11980a";
            string manifest = graphics ? ManagedPath(cache, folder + "mod.xml") : null;
            string settings = dynamics ? ManagedPath(cache, Dynamics.Substring("modloader/".Length)) : null;
            if (!File.Exists(manifest) && !File.Exists(settings)) return;
            // Use the player's own per-account lock, even across installations.
            string gate = ManagedPath(Path.GetDirectoryName(cache), "session.lock");
            try { session = File.Open(gate, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None); }
            catch (IOException e) { throw new IOException("Close all Race'n'Chase windows before updating.", e); }
            var generated = new Dictionary<string,string>();
            if (File.Exists(manifest) && Digest(manifest) == registration)
            {
                generated.Add(folder + "mod.xml", registration);
                generated.Add(folder + "native/PixelGFX.val", binary);
                generated.Add(folder + "PixelGFX.ini", "4ae0c259a2f02f32bf6b6cd885087e08f15b0dca317e9d9a2e24f37e895934dc");
                generated.Add("valkyrie-pixelgfx/gta2k-pixelgfx.val", binary);
            }
            if (File.Exists(settings))
            {
                // Only clear a stock copy or byte-identical settings already
                // preserved by this update. Leave other installations' edits alone.
                string hash = Digest(settings);
                if (hash == tuning || (plan.RetiredTuning != null && hash == plan.Personal[Dynamics]))
                    generated.Add(Dynamics.Substring("modloader/".Length), hash);
            }
            foreach (var item in generated)
            {
                string path = ManagedPath(cache, item.Key);
                if (!File.Exists(path) || Digest(path) != item.Value) continue;
                string saved = Path.Combine(backup, "generated", item.Key);
                Directory.CreateDirectory(Path.GetDirectoryName(saved));
                File.Move(path, saved);
                undo.Push(() => File.Move(saved, path));
                Check(Digest(saved) == item.Value, "Cached mod changed during update.");
            }
        }

        // Commit only verified release members. Leave all unrelated files in
        // place, including the running updater, userfiles, and external mods.
        public static void InstallInPlace(Plan plan, Action<string,int> progress, string expectedBaseHash)
        {
            if (plan == null) throw new ArgumentNullException("plan");
            progress = progress ?? delegate {};
            string root = Local(plan.Source);
            Check(plan.Basis == null || plan.Basis == expectedBaseHash, "Wrong update base.");
            var previous = InventoryFiles(root, expectedBaseHash);
            string current = PackagePlayer(previous);
            Check(current == plan.CurrentPlayer && previous[current] == plan.CurrentPlayerHash,
                "The installed game executable does not match the previous release.");
            string parent = Path.GetDirectoryName(root);
            string id = Guid.NewGuid().ToString("N");
            string stage = Path.Combine(parent, ".rnc-ready-" + id);
            string backup = Path.Combine(parent, ".rnc-rollback-" + id);
            Check(!Directory.Exists(stage) && !File.Exists(stage), "Unable to reserve the staging folder.");
            Directory.CreateDirectory(stage);
            bool keepBackup = false, created = false;
            try
            {
                var staged = PrepareUpdate(plan, Local(stage), previous,
                    (text, percent) => progress(text, percent * 9 / 10));
                Check(plan.InventoryHash != null, "In-place updates require a release inventory.");
                var next = InventoryFiles(stage, plan.InventoryHash);
                string player = PackagePlayer(next);
                var remove = new Dictionary<string,string>(Names);
                var write = new Dictionary<string,string>(Names);
                progress("Checking for local changes", 91);
                foreach (string key in previous.Keys.Union(next.Keys, Names))
                {
                    string path = ManagedPath(root, key);
                    string oldHash, newHash;
                    bool owned = previous.TryGetValue(key, out oldHash);
                    bool wanted = next.TryGetValue(key, out newHash);
                    bool exists = File.Exists(path);
                    Check(exists || !owned || Names.Equals(key, Control) ||
                        key.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase),
                        "A verified game file is missing: " + key);
                    if (exists)
                    {
                        // Some players configured Redux's re3 host themselves.
                        // An identical declaration can remain in place. Never
                        // replace a different personal configuration.
                        if (!owned && Names.Equals(key, "cleo/.config/manifest.json") && Digest(path) == newHash)
                            continue;
                        Check(owned, "A local file conflicts with this release: " + key);
                        string actual = Digest(path);
                        if (Names.Equals(key, Control))
                        {
                            // We staged the merged control file. Avoid rewriting
                            // player preferences when the default template is unchanged.
                            if (oldHash == newHash) continue;
                            newHash = staged[key];
                        }
                        else if (Names.Equals(key, Dynamics) && actual != oldHash)
                        {
                            if (wanted) continue;
                            Check(plan.RetiredTuning != null && plan.Personal[Dynamics] == actual,
                                "Vehicle settings changed during the update.");
                            write.Add(plan.RetiredTuning, actual);
                        }
                        else if (key.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase) && oldHash == newHash)
                            continue; // FirstLaunch resolves portable links locally.
                        else Check(actual == oldHash || (current == LegacyPlayer && player == Player &&
                            wanted && ResolvedBetaLink(path, key, root, actual)), "Locally modified release file: " + key);
                        if (actual == newHash) continue;
                        remove.Add(key, actual);
                    }
                    if (wanted) write.Add(key, newHash);
                }
                Unchanged(plan);
                Check(!Directory.Exists(backup) && !File.Exists(backup), "Cannot reserve rollback folder.");
                Directory.CreateDirectory(backup);
                created = true;
                var undo = new Stack<Action>();
                FileStream session = null;
                try
                {
                    // Keep the game unavailable until every other file is in place.
                    bool retainPlayer = current == player && !remove.ContainsKey(current);
                    if (retainPlayer)
                    {
                        remove.Add(player, previous[player]);
                        write.Add(player, next[player]);
                    }
                    foreach (var pair in remove.OrderByDescending(x => Names.Equals(x.Key, current)))
                    {
                        string path = ManagedPath(root, pair.Key);
                        string saved = ManagedPath(backup, Stored(pair.Key));
                        Directory.CreateDirectory(Path.GetDirectoryName(saved));
                        Check(Digest(path) == pair.Value, "Local file changed during update: " + pair.Key);
                        File.Move(path, saved);
                        undo.Push(() => File.Move(saved, path));
                        Check(Digest(saved) == pair.Value, "Local file changed during update: " + pair.Key);
                    }
                    RetireCachedProvider(previous, next, backup, undo, ref session, plan);
                    progress("Applying verified changes", 95);
                    foreach (var pair in write.OrderBy(x => Names.Equals(x.Key, player)))
                    {
                        string path = ManagedPath(root, pair.Key);
                        string input = ManagedPath(retainPlayer && Names.Equals(pair.Key, player) ? backup : stage, Stored(pair.Key));
                        var missing = new Stack<string>();
                        for (string dir = Path.GetDirectoryName(path); !Directory.Exists(dir); dir = Path.GetDirectoryName(dir))
                            missing.Push(dir);
                        foreach (string dir in missing)
                        {
                            Directory.CreateDirectory(dir);
                            undo.Push(() => { if (EmptyFolder(dir)) Directory.Delete(dir); });
                        }
                        Check(Digest(input) == pair.Value, "Staged file changed during update: " + pair.Key);
                        File.Move(input, path);
                        // Never move an edited file into disposable staging. If it
                        // occupies an old file's path, retain that original for recovery.
                        undo.Push(() => {
                            if (File.Exists(path) && Digest(path) == pair.Value) File.Move(path, input);
                        });
                    }
                    progress("Verifying the updated installation", 98);
                    Check(MatchesInventory(root, plan.InventoryHash), "Final installation verification failed.");
                }
                catch (Exception failure)
                {
                    Exception rollback = null;
                    while (undo.Count > 0)
                    {
                        try { undo.Pop()(); }
                        catch (Exception error) { if (rollback == null) rollback = error; }
                    }
                    if (rollback != null)
                    {
                        keepBackup = true;
                        throw new IOException("Rollback could not restore every file. Recover previous files from " + backup,
                            new AggregateException(failure, rollback));
                    }
                    throw;
                }
                finally { if (session != null) session.Dispose(); }
            }
            finally
            {
                if (created && !keepBackup) Directory.Delete(Local(backup), true);
                if (Directory.Exists(stage)) Directory.Delete(Local(stage), true);
            }
            progress("Update complete", 100);
        }

        static Dictionary<string,string> StagePackage(Plan plan, string stage, Action<string,int> progress,
                                                     Dictionary<string,string> previous = null)
        {
            Dictionary<string,string> expected;
            Package(plan, stage, progress, out expected, previous);
            if (plan.InventoryHash != null)
            {
                var inventory = InventoryFiles(stage, plan.InventoryHash);
                Check(inventory.Count == expected.Count && inventory.All(x =>
                    expected.ContainsKey(x.Key) && expected[x.Key] == x.Value),
                    "The embedded inventory differs from the release manifest.");
            }
            return expected.Where(f => (plan.Reused == null || !plan.Reused.Contains(f.Key)) &&
                NeedsStaging(f.Key, f.Value, previous))
                .ToDictionary(f => f.Key, f => f.Value, Names);
        }

        static void ScanFiles(string stage, Dictionary<string,string> expected, Action<string,int> progress)
        {
            progress("Scanning files with Microsoft Defender", 80);
            Scan(Local(stage));
            progress("Checking files", 93);
            Check(!Holds().Overlaps(expected.Values), "A component was placed on security hold.");
            Check(new HashSet<string>(Paths(Local(stage), ""), Names).SetEquals(expected.Keys.Select(Stored)),
                "The staged files changed after verification.");
            foreach (var file in expected)
                Check(Digest(Path.Combine(stage, Stored(file.Key))) == file.Value, "A staged file changed after verification.");
        }

        // First launch rejects a package inside the player's original game.
        // Leave the generic empty check unchanged for rollback and downloads.
        internal static bool FreshDestination(string path)
        {
            return EmptyFolder(path, true);
        }

        internal static bool EmptyFolder(string path, bool forInstall = false)
        {
            try
            {
                string root = Local(path);
                if (!Directory.Exists(root) || Directory.EnumerateFileSystemEntries(root).Any()) return false;
                if (forInstall)
                    for (string parent = Path.GetDirectoryName(root); parent != null; parent = Path.GetDirectoryName(parent))
                    {
                        string models = Path.Combine(parent, "models");
                        if (!Directory.Exists(models) || !Directory.Exists(Path.Combine(parent, "data"))) continue;
                        Plain(models);
                        if (File.Exists(Path.Combine(parent, "gta3.exe")) ||
                            (File.Exists(Path.Combine(models, "gta3.dir")) && File.Exists(Path.Combine(models, "gta3.img"))))
                            return false;
                    }
                return true;
            }
            catch (InvalidDataException) { return false; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
            catch (ArgumentException) { return false; }
            catch (NotSupportedException) { return false; }
            catch (System.Security.SecurityException) { return false; }
        }

        internal static void InstallFresh(string destination, string zip, Action<string,int> progress)
        {
            progress = progress ?? delegate {};
            Check(FreshDestination(destination), "Choose an existing empty folder on a local drive outside GTA III.");
            string root = Local(destination);
            var plan = new Plan { Zip = Local(zip) };
            string stage = Path.Combine(Path.GetDirectoryName(root), ".rnc-" + Guid.NewGuid().ToString("N"));
            Check(!Directory.Exists(stage) && !File.Exists(stage), "Unable to reserve the staging folder.");
            Directory.CreateDirectory(stage);
            try
            {
                var files = StagePackage(plan, Local(stage), progress);
                Check(plan.InventoryHash != null, "A fresh installation requires a release inventory.");
                ScanFiles(stage, files, progress);
                progress("Installing files", 95);
                Check(FreshDestination(root), "The selected folder is no longer empty, accessible or separate from GTA III.");
                // Preserve the selected directory and its permissions. Never overwrite
                // anything that arrives during installation, even during rollback.
                var folders = new HashSet<string>(Names);
                foreach (string key in files.Keys)
                    for (int i = key.IndexOf('/'); i >= 0; i = key.IndexOf('/', i + 1))
                        folders.Add(key.Substring(0, i));
                var moved = new Stack<string>();
                var created = new Stack<string>();
                try
                {
                    foreach (string folder in folders.OrderBy(k => k.Length))
                    {
                        string path = ManagedPath(Local(root), folder);
                        Check(!Directory.Exists(path), "The selected folder changed during installation.");
                        Directory.CreateDirectory(path);
                        created.Push(path);
                    }
                    string player = PackagePlayer(files);
                    foreach (var key in files.Keys.OrderBy(k => Names.Equals(k, player)))
                    {
                        File.Move(Local(Path.Combine(stage, Stored(key))), ManagedPath(Local(root), key));
                        moved.Push(key);
                    }
                    progress("Verifying the installation", 99);
                    Check(new HashSet<string>(Paths(Local(root), "", false, true), Names)
                        .SetEquals(files.Keys.Concat(folders.Select(k => k + "/"))) &&
                        files.All(f => Digest(ManagedPath(root, f.Key)) == f.Value),
                        "The selected folder changed during installation.");
                }
                catch
                {
                    foreach (string key in moved)
                    {
                        string path = ManagedPath(Local(root), key);
                        if (File.Exists(path) && Digest(path) == files[key])
                            File.Move(path, ManagedPath(Local(stage), Stored(key)));
                    }
                    foreach (string path in created)
                        if (EmptyFolder(path)) Directory.Delete(path);
                    throw;
                }
            }
            finally
            {
                if (Directory.Exists(stage)) Directory.Delete(Local(stage), true);
            }
            progress("Installation complete", 100);
        }

        static Dictionary<string,string> PrepareUpdate(Plan plan, string stage,
            Dictionary<string,string> previous, Action<string,int> progress)
        {
            progress("Checking the original installation", 0);
            Unchanged(plan);
            var expected = StagePackage(plan, stage, progress, previous);
            // Personal files stay in place. Only merge changed defaults and
            // prepare an explicit relocation of retired vehicle settings.
            progress("Checking saves and preferences", 73);
            if (plan.Personal.ContainsKey(Control) && expected.ContainsKey(Control) && previous[Control] != expected[Control])
            {
                string dest = ManagedPath(stage, Control);
                string text = Settings(Local(Path.Combine(plan.Source, Control)), dest);
                File.WriteAllText(dest, text, Utf8);
                using (var data = new MemoryStream(Utf8.GetBytes(text))) expected[Control] = Hash(data);
            }
            if (plan.RetiredTuning != null)
            {
                string dest = ManagedPath(stage, plan.RetiredTuning);
                Directory.CreateDirectory(Path.GetDirectoryName(dest));
                File.Copy(Local(Path.Combine(plan.Source, Dynamics)), dest);
                expected.Add(plan.RetiredTuning, plan.Personal[Dynamics]);
            }
            ScanFiles(stage, expected, progress);
            Unchanged(plan);
            return expected;
        }
    }
}
