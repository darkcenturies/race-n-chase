// Called on the engine's profile STA. The game owns the process and session lifetime.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;
using System.Xml.Linq;

namespace GtaCollection
{
    public static class FirstLaunch
    {
        static readonly string Root = AppDomain.CurrentDomain.BaseDirectory;
        static readonly string Mods = Path.Combine(Root, "modloader");
        static readonly string[] Links = { "Demo.lnk", "GTA III Beta.lnk" };
        static readonly string[] Modes = { "--demo", "--story" };
        internal static readonly HashSet<string> MissingPlugins = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern bool CreateHardLink(string link, string existing, IntPtr reserved);

        internal static string Hash(string path)
        {
            using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read, 65536))
            using (var sha = new SHA256Cng())
                return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").ToLowerInvariant();
        }

        static void SetIcons()
        {
            // Explorer caches an absolute icon path. Refresh only the two Beta links.
            try
            {
                dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                string exe = Path.Combine(Root, "re3.exe");
                for (int i = 0; i < Links.Length; ++i)
                {
                    string path = BetaAssets.CheckedPath(Root, Links[i]);
                    if (!File.Exists(path)) continue;
                    dynamic link = shell.CreateShortcut(path);
                    if (link.Arguments != Modes[i] || link.IconLocation == exe + ",0") continue;
                    link.TargetPath = exe;
                    link.IconLocation = exe + ",0";
                    link.Save();
                }
            }
            catch (COMException) { } // Read-only package or shell automation unavailable.
            catch (UnauthorizedAccessException) { }
        }

        static HashSet<string> LinkStamps()
        {
            var result = new HashSet<string>();
            foreach (string link in Links)
            {
                string path = BetaAssets.CheckedPath(Root, link);
                if (!File.Exists(path)) continue;
                using (var file = File.OpenRead(path))
                {
                    string stamp = BetaAssets.Stamp(file, path);
                    if (stamp == null) return null;
                    result.Add(stamp);
                }
            }
            return result;
        }

        static void RefreshIcons(string cache)
        {
            // Avoid starting the shell automation server on every launch.
            try
            {
                string path = BetaAssets.CheckedPath(cache, "shortcut-icons.txt");
                var previous = File.Exists(path) ? new HashSet<string>(File.ReadAllLines(path)) : new HashSet<string>();
                var links = LinkStamps();
                if (links != null && previous.SetEquals(links)) return;
                SetIcons();
                links = LinkStamps();
                if (links != null) BetaAssets.SaveReceipt(path, previous, links);
            }
            catch (IOException) { } // Cosmetic refresh is optional on read-only installs.
            catch (UnauthorizedAccessException) { }
        }

        static void Plain(string path)
        {
            if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Unexpected linked path " + path);
        }

        internal static bool ProgramFile(string name)
        {
            switch (Path.GetExtension(name).ToLowerInvariant())
            {
                case ".dll": case ".exe": case ".asi": case ".val": return true;
                default: return false;
            }
        }

        internal static void Mount(FileInfo source, FileInfo target, string expected)
        {
            bool binary = ProgramFile(source.Name);
            if (binary && (expected == null || Hash(source.FullName) != expected))
                throw new InvalidDataException("Unverified program file " + source.FullName);
            if (target.Exists)
            {
                if (target.Length == source.Length && target.LastWriteTimeUtc == source.LastWriteTimeUtc &&
                    (!binary || Hash(target.FullName) == expected)) return;
                target.Delete();
            }
            else Directory.CreateDirectory(target.DirectoryName);
            if (!CreateHardLink(target.FullName, source.FullName, IntPtr.Zero))
                File.Copy(source.FullName, target.FullName);
        }

        static IEnumerable<string> LooseFiles(string folder)
        {
            Plain(folder);
            foreach (string file in Directory.EnumerateFiles(folder)) yield return file;
            foreach (string child in Directory.EnumerateDirectories(folder))
                foreach (string file in LooseFiles(child)) yield return file;
        }

        static bool InternalFolder(string name)
        {
            return new[] { "GTA 2000", "GTA III Beta", "GTA III Beta Story", "shared", "Oicho-Kabu Casino" }
                .Contains(name, StringComparer.OrdinalIgnoreCase);
        }

        static void Register(string cache, XElement map)
        {
            var cacheFiles = new BetaAssets.LayoutFiles(cache, true);
            foreach (XElement dir in map.Elements("directory"))
                cacheFiles.EnsureDirectory((string)dir.Attribute("path"));
            string registrations = BetaAssets.CheckedPath(cache, "verified-registrations.txt");
            var previous = File.Exists(registrations) ? new HashSet<string>(File.ReadAllLines(registrations)) : new HashSet<string>();
            var current = new HashSet<string>();
            foreach (XElement item in map.Elements("metadata"))
            {
                string path = (string)item.Attribute("path");
                if (!new[] { "mod.xml", "collection-pack.xml", "bundled-mods.xml", "original-files.xml", "story.scmpatch" }
                    .Contains(Path.GetFileName(path))) throw new InvalidDataException("Invalid registration " + path);
                var target = cacheFiles.Resolve(path);
                string expected = (string)item.Attribute("sha");
                // Only data registrations can reuse a stamp. Check executable
                // providers separately even on an otherwise unchanged install.
                if (target.Exists)
                    using (var input = File.OpenRead(target.FullName))
                    {
                        string stamp = BetaAssets.Stamp(input, expected);
                        if ((stamp != null && previous.Contains(stamp)) || Hash(target.FullName) == expected)
                        {
                            if (stamp != null) current.Add(stamp);
                            continue;
                        }
                    }
                Directory.CreateDirectory(target.DirectoryName);
                string temp = target.FullName + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try
                {
                    File.WriteAllBytes(temp, Convert.FromBase64String(item.Value));
                    if (Hash(temp) != expected) throw new InvalidDataException("Changed registration " + path);
                    // A previous cache entry may be a hard link to an older installation.
                    if (target.Exists) File.Replace(temp, target.FullName, null);
                    else File.Move(temp, target.FullName);
                }
                finally { if (File.Exists(temp)) File.Delete(temp); }
                using (var input = File.OpenRead(target.FullName))
                {
                    string stamp = BetaAssets.Stamp(input, expected);
                    if (stamp != null) current.Add(stamp);
                }
            }
            BetaAssets.SaveReceipt(registrations, previous, current);
        }

        // Alpha payloads live under engine/ and are invisible to the other profiles.
        // Reuse the base layout's registrations and files for shared mods.
        internal static HashSet<string> AlphaMods { get; private set; }
        internal static HashSet<string> AlphaDefaults { get; private set; }

        internal static void SelectPack(XElement map, string mode)
        {
            AlphaMods = AlphaDefaults = null;
            if (mode != "--alpha") return;
            XElement pack = map.Elements("open-alpha").SingleOrDefault();
            if (pack == null || (string)pack.Attribute("story") != "retail")
                throw new InvalidDataException("This installation does not include Open Alpha.");
            var ids = pack.Elements("include").Select(row => (string)row.Attribute("id")).ToArray();
            var allowed = new HashSet<string>(ids, StringComparer.Ordinal);
            if (allowed.Count != ids.Length || ids.Any(String.IsNullOrWhiteSpace) ||
                !allowed.Contains("masks-campaign") || allowed.Overlaps(new[] {
                    "g2k-story", "iii-alpha-demo", "iii-beta-demo", "beta-darkel", "valkyrie-darkel-missions" }))
                throw new InvalidDataException("Invalid Open Alpha mod selection.");
            var defaults = new HashSet<string>(pack.Elements("include")
                .Where(e => (bool?)e.Attribute("enabled") == true).Select(e => (string)e.Attribute("id")));
            if (!defaults.Contains("masks-campaign"))
                throw new InvalidDataException("Open Alpha requires its world.");
            var rows = pack.Elements().Where(e => e.Name != "include").ToList();
            var targets = new HashSet<string>(map.Elements().Select(e => (string)e.Attribute("path")),
                                               StringComparer.OrdinalIgnoreCase);
            foreach (var row in rows)
            {
                string path = (string)row.Attribute("path") ?? "";
                if ((row.Name != "file" && row.Name != "metadata" && row.Name != "directory") ||
                    !path.StartsWith("modloader/GTA 2000/", StringComparison.Ordinal) || !targets.Add(path))
                    throw new InvalidDataException("Invalid or duplicate Open Alpha resource " + path);
                if (row.Name == "file")
                {
                    string source = (string)row.Attribute("src") ?? "";
                    if (ProgramFile(source) != ProgramFile(path) ||
                        (ProgramFile(path) && !(path.EndsWith(".val") && source.EndsWith(".val"))))
                        throw new InvalidDataException("Invalid Open Alpha program " + path);
                }
            }
            map.Add(rows);
            AlphaMods = allowed;
            AlphaDefaults = defaults;
        }

        internal static void Stage(string cache, XElement map, Action<int> completed = null)
        {
            // Optional code stays with the mod in the installed library. Never
            // let stale cache contents reactivate a removed provider.
            MissingPlugins.Clear();
            var nativeFiles = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var options = new ParallelOptions { MaxDegreeOfParallelism = 4 };
            var binaries = new List<KeyValuePair<string,string>>();
            const string pixel = "modloader/PixelGFX/PixelGFX.asi";
            // Older players leave a registration in the per-account cache.
            // It must never advertise a provider absent from this installation.
            if (!File.Exists(BetaAssets.CheckedPath(Root, pixel)) &&
                (map.Elements("file").Any(row => (string)row.Attribute("src") == pixel) ||
                 File.Exists(BetaAssets.CheckedPath(cache, "modloader/shared/PixelGFX/mod.xml"))))
                MissingPlugins.Add("pixelgfx");
            foreach (var plugin in map.Elements("native"))
            {
                string path = BetaAssets.CheckedPath(Root, (string)plugin.Attribute("path"));
                nativeFiles.Add(path);
                if (!File.Exists(path)) MissingPlugins.Add((string)plugin.Attribute("id"));
                else binaries.Add(new KeyValuePair<string,string>(path, (string)plugin.Attribute("sha")));
            }
            // Validate providers while the directory and registration pass
            // checks its own files. Neither task may schedule a mount yet.
            try
            {
                Parallel.Invoke(options, () => Register(cache, map), () =>
                    Parallel.ForEach(binaries, options, provider => {
                        if (!String.Equals(Hash(provider.Key), provider.Value, StringComparison.OrdinalIgnoreCase))
                            throw new InvalidDataException("Unverified program file " + provider.Key);
                    }));
            }
            catch (AggregateException error) { throw error.Flatten().InnerExceptions[0]; }
            // Each destination folder stays on one worker. This preserves
            // declaration order for repeated targets and keeps batched folder
            // listings private. Mount still verifies both copies of binaries.
            var folders = new Dictionary<string, List<XElement>>(StringComparer.OrdinalIgnoreCase);
            foreach (XElement file in map.Elements("file"))
            {
                string path = (string)file.Attribute("path") ?? "";
                string parent = path.Substring(0, Math.Max(0, path.LastIndexOf('/')));
                List<XElement> batch;
                if (!folders.TryGetValue(parent, out batch)) folders.Add(parent, batch = new List<XElement>());
                batch.Add(file);
            }
            Action<List<XElement>,BetaAssets.LayoutFiles,BetaAssets.LayoutFiles> applyBatch =
                (batch, packageFiles, targets) =>
        {
            foreach (var file in batch)
            {
                string relative = (string)file.Attribute("src");
                if (MissingPlugins.Contains("pixelgfx") &&
                    relative.StartsWith("modloader/PixelGFX/", StringComparison.OrdinalIgnoreCase)) continue;
                var source = packageFiles.Resolve(relative);
                string expected = (string)file.Attribute("sha");
                if (!relative.Contains("/"))
                {
                    // Program dependencies live beside re3.exe, never in the data cache.
                    if (Hash(source.FullName) != expected) throw new InvalidDataException("Unverified program file " + source);
                    continue;
                }
                Mount(source, targets.Resolve((string)file.Attribute("path")), expected);
            }
        };
            // One set of checked parent paths per worker. Leaf entries are
            // consumed on lookup so a repeated target sees the latest write.
            try
            {
                Parallel.ForEach(folders.Values, options,
                    () => Tuple.Create(new BetaAssets.LayoutFiles(Root, true), new BetaAssets.LayoutFiles(cache, true)),
                    (batch, state, worker) => {
                        applyBatch(batch, worker.Item1, worker.Item2);
                        if (completed != null) completed(batch.Count);
                        return worker;
                    }, worker => {});
            }
            catch (AggregateException error) { throw error.Flatten().InnerExceptions[0]; }

            var reserved = new HashSet<string>(map.Elements("mod").Select(m => (string)m.Attribute("name")),
                                               StringComparer.OrdinalIgnoreCase);
            if (map.Elements("file").Any(row => (string)row.Attribute("src") == pixel)) reserved.Add("PixelGFX");
            string library = BetaAssets.CheckedPath(cache, "modloader");
            var owned = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            Plain(Mods);
            var looseFiles = new BetaAssets.LayoutFiles(Mods);
            var addOns = new BetaAssets.LayoutFiles(library);
            foreach (string dir in Directory.GetDirectories(Mods))
            {
                string name = Path.GetFileName(dir);
                if (name.StartsWith(".") || reserved.Contains(name)) continue;
                if (InternalFolder(name)) throw new IOException("Choose a different add-on name for " + name);
                foreach (string file in LooseFiles(dir))
                {
                    if (nativeFiles.Contains(file)) continue; // already verified in its own folder
                    string rel = file.Substring(Mods.Length + 1);
                    string path = rel.Replace('\\', '/');
                    Mount(looseFiles.Resolve(path), addOns.Resolve(path), null);
                    owned.Add(rel);
                }
            }
            string list = BetaAssets.CheckedPath(cache, "add-ons.txt");
            var old = File.Exists(list) ? File.ReadAllLines(list) : null;
            if (old != null)
                foreach (string rel in old)
                {
                    if (owned.Contains(rel) || Path.IsPathRooted(rel) || rel.Contains("..") || rel.Contains(":") ||
                        rel.Contains("/") || !rel.Contains("\\") || rel.StartsWith(".")) continue;
                    // The old receipt is mutable. Never let it remove a bundled mod.
                    string first = rel.Substring(0, rel.IndexOf('\\'));
                    if (InternalFolder(first) || reserved.Contains(first)) continue;
                    string path = BetaAssets.CheckedPath(library, rel.Replace('\\', '/'));
                    if (File.Exists(path)) File.Delete(path);
                }
            if (old == null || !owned.SetEquals(old))
                File.WriteAllLines(list, owned);
        }

        static string Pick(string reason)
        {
            using (var picker = new FolderBrowserDialog())
            {
                picker.Description = reason + "Select the folder containing your clean classic PC GTA III game data.";
                picker.ShowNewFolderButton = false;
                return picker.ShowDialog() == DialogResult.OK ? picker.SelectedPath : null;
            }
        }

        internal static string Original(string cache, string supplied, Func<string, string> pick, XElement recipes = null)
        {
            string saved = BetaAssets.CheckedPath(cache, "profiles/GTA III.path");
            RaceControl.Ensure(Root);
            string previous = supplied == null ? RaceControl.Read(Root, "Game", "DataPath") : null;
            string original = supplied ?? previous;
            string reason = "";
            for (;;)
            {
                if (String.IsNullOrWhiteSpace(original))
                {
                    original = pick(reason);
                    if (original == null) return null;
                }
                try
                {
                    original = Path.GetFullPath(original);
                    if (!Directory.Exists(original)) throw new DirectoryNotFoundException(original);
                    Plain(original);
                    string data = original.TrimEnd('\\') + "\\";
                    string package = Root.TrimEnd('\\') + "\\";
                    if (data.StartsWith(package, StringComparison.OrdinalIgnoreCase) ||
                        package.StartsWith(data, StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException("Choose a separate classic installation.");
                    BetaAssets.ValidateImport(original, recipes, cache);
                    break;
                }
                catch (Exception ex)
                {
                    if (supplied != null || !(ex is IOException || ex is InvalidDataException ||
                        ex is UnauthorizedAccessException || ex is ArgumentException || ex is NotSupportedException)) throw;
                    reason = "The selected game data is missing or incompatible. ";
                    original = null;
                }
            }
            if (supplied == null && previous != original)
                RaceControl.Write(Root, "Game", "DataPath", original);
            if (!File.Exists(saved) || File.ReadAllText(saved).Trim() != original)
                File.WriteAllText(saved, original + Environment.NewLine);
            return original;
        }

        static bool TestMode(string[] args)
        {
#if RNC_PLAYER
            return false;
#else
            int offset = args.Length == 0 || args[0] == "--test" ? 0 : args[0] == "--preset" ? 2 : 1;
            return args.Length == offset + 3 && (args[offset] == "--test" ||
                (args[offset] == "--session" && args[offset + 1] == "--test"));
#endif
        }

        public static string Cache(string[] args)
        {
            return CacheFor(TestMode(args), args.Length > 0 && args[0] == "--alpha");
        }

        static string CacheFor(bool test, bool alpha)
        {
            return test ? BetaAssets.CheckedPath(Root, alpha ? ".test-alpha" : ".test") :
                BetaAssets.CheckedPath(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                       alpha ? "Race-n-Chase/Open Alpha" : "Race-n-Chase/Open Beta");
        }

        // Publish complete files only. A failed import can be retried without
        // replacing a slot or removing the player's only copy in an old profile.
        static void ImportFile(string target, Action<Stream> write)
        {
            string folder = Path.GetDirectoryName(target);
            Directory.CreateDirectory(folder);
            string temp = Path.Combine(folder, Path.GetRandomFileName());
            var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None);
            try
            {
                using (output) write(output);
                File.Move(temp, target);
            }
            finally { if (File.Exists(temp)) File.Delete(temp); }
        }

        static void ImportFile(string target, string source)
        {
            using (var input = File.OpenRead(source)) ImportFile(target, input.CopyTo);
        }

        static void ImportProfile(string source, string target, string receipt)
        {
            string marker = BetaAssets.CheckedPath(target, receipt);
            if (File.Exists(marker) || !Directory.Exists(source)) return;
            var report = new List<string> { "Legacy save import complete. Original files kept." };
            foreach (string file in LooseFiles(source))
            {
                Plain(file);
                string ext = Path.GetExtension(file).ToLowerInvariant();
                if (Path.GetFileName(file).StartsWith(".import-", StringComparison.OrdinalIgnoreCase) ||
                    !new[] { ".b", ".sav", ".set", ".ini", ".cfg", ".txt", ".json", ".dat", ".rep",
                             ".jpg", ".jpeg", ".png", ".bmp" }.Contains(ext)) continue;
                string name = file.Substring(source.Length + 1).Replace('\\', '/');
                string destination = BetaAssets.CheckedPath(target, name);
                // A sidecar belongs to one exact save. Never attach it to a
                // different slot or put an imported save over a stale sidecar.
                bool slot = ext == ".b";
                string extra = slot ? BetaAssets.CheckedPath(source, name + ".darkel") : null;
                string sidecar = slot ? BetaAssets.CheckedPath(target, name + ".darkel") : null;
                bool exists = File.Exists(destination);
                if (Directory.Exists(destination) || (exists && Hash(destination) != Hash(file)) ||
                    (slot && (Directory.Exists(sidecar) || (File.Exists(sidecar) &&
                        (!exists || !File.Exists(extra) || Hash(sidecar) != Hash(extra))))))
                {
                    report.Add("Kept existing file or slot: " + name);
                    continue;
                }
                if (!exists) ImportFile(destination, file);
                if (slot && File.Exists(extra) && !File.Exists(sidecar))
                    ImportFile(sidecar, extra);
            }
            ImportFile(marker, stream => {
                byte[] text = Encoding.UTF8.GetBytes(String.Join(Environment.NewLine, report));
                stream.Write(text, 0, text.Length);
            });
        }

        internal static void MigrateSaves(string target, string profileSaves, string cache)
        {
            string mode = Path.GetFileName(target);
            if (!new[] { "classic", "demo", "story", "forever", "milsim" }.Contains(mode) ||
                !String.Equals(target, BetaAssets.CheckedPath(Root, "userfiles/" + mode), StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Invalid portable save folder.");
            if (new[] { ".test", ".test-milsim" }.Contains(Path.GetFileName(cache), StringComparer.OrdinalIgnoreCase) ||
                Environment.GetCommandLineArgs().LastOrDefault() == "--prepare-only") return;
            Plain(cache);
            string profile = Path.GetDirectoryName(profileSaves);
            string variant = Path.GetFileName(profile);
            string edition = Path.GetFileName(Path.GetDirectoryName(profile));
            string expected = mode == "demo" ? "GTA III Beta" : mode == "story" ? "GTA III Beta Story" :
                              mode == "forever" ? "GTA III Forever" : "Clean re3";
            string cacheName = mode == "milsim" ? "Military Simulation" : "Open Beta";
            string relative = "profiles/" + edition + "/" + variant + "/userfiles";
            string source = BetaAssets.CheckedPath(cache, relative);
            if (edition != expected || Path.GetFileName(cache) != cacheName ||
                !String.Equals(source, profileSaves, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Invalid legacy save folder.");
            // Import only the active variant. Settings and generated game data stay
            // in the cache. Receipts move with the profile so deletions stay deleted.
            ImportProfile(source, target, ".import-cache-" + variant + ".txt");
            ImportProfile(BetaAssets.CheckedPath(Root, cacheName + "/" + relative), target,
                          ".import-portable-" + variant + ".txt");
        }

        public static int Run(string[] args, Func<string[], int> play, Action<int> window = null,
                              Func<string[], Task> discover = null)
        {
            Directory.SetCurrentDirectory(Root);
#if RNC_PLAYER
            if (args.Contains("--test") || args.Contains("--verify-beta")) return 2;
#endif
            bool test = TestMode(args);
            if (args.Length == 0 || args[0] == "--test")
                args = new[] { "--stock" }.Concat(args).ToArray();
            string mode = args[0];
            string name = null;
            if (mode == "--preset" && args.Length >= 2)
            {
                name = args[1];
                args = args.Skip(1).ToArray();
            }
            bool session = args.Length >= 2 && args[1] == "--session";
            bool install = args.Length == 2 && args[1] == "--prepare-only" && name == null;
            string cache = null;
            try
            {
                if (mode == "--icons" && args.Length == 1) { SetIcons(); return 0; }
                if (mode == "--preset") RaceControl.CheckName(name);
                if ((!Modes.Contains(mode) && mode != "--preset" && mode != "--stock" && mode != "--alpha") || (args.Length > 1 && !install && !test && !(session && args.Length == 2)) ||
                    (test && !new[] { "play", "verify", "prepare" }.Contains(args[3])))
                    throw new ArgumentException("Open re3.exe or use --preset followed by the preset name.");
                cache = CacheFor(test, mode == "--alpha");
                Directory.CreateDirectory(cache);
                Plain(cache);
                BetaAssets.CheckedPath(cache, "session.lock");
                // This STA owns the session from validation through game exit.
                // Keep the lock across both phases, even on a direct launch.
                string engine = BetaAssets.CheckedPath(Root, "re3.exe");
                using (SetupGuard.OpenSession(cache))
                {
#if !RNC_PLAYER
                    // Resolve the pinned verification translator concurrently with
                    // the data layout. No library loads before both checks finish.
                    bool dxvk = test && args[3] == "verify" && Environment.GetEnvironmentVariable("RNC_VERIFY_DXVK") == "1";
                    var renderer = dxvk ? Task.Run(() => Hash(BetaAssets.CheckedPath(Root, "renderers/vulkan/d3d9.dll"))) : null;
#endif

                    XElement map;
                    using (var stream = File.OpenRead(BetaAssets.CheckedPath(Root, "engine/layout.gz")))
                    using (var inflater = new GZipStream(stream, CompressionMode.Decompress))
                        map = XElement.Load(inflater);
                    if (Hash(BetaAssets.CheckedPath(Root, "engine/Flac.dll")) != (string)map.Attribute("decoder"))
                        throw new InvalidDataException("The audio decoder does not match this build.");
                    SetupGuard.CheckEngine(engine, (string)map.Attribute("player"), Hash);
                    SelectPack(map, mode);
                    if (!session && !test && !install) RefreshIcons(cache);
                    string profiles = BetaAssets.CheckedPath(cache, "profiles");
                    Directory.CreateDirectory(profiles);
                    if (name != null) mode = RaceControl.Select(Root, name);
                    string supplied = null;
#if !RNC_PLAYER
                    if (test)
                    {
                        // Explicit --session is retained for existing test callers.
                        supplied = session ? Environment.GetEnvironmentVariable("RNC_TEST_ORIGINAL") ??
                            File.ReadAllText(BetaAssets.CheckedPath(profiles, "GTA III.path")).Trim() : Path.GetFullPath(args[2]);
                        if (String.IsNullOrWhiteSpace(supplied)) throw new InvalidDataException("Missing test game path.");
                    }
#endif

                    if (install)
                    {
                        supplied = RaceControl.Read(Root, "Game", "DataPath");
                        if (String.IsNullOrWhiteSpace(supplied))
                            throw new InvalidDataException("Choose your game installation before preparing profiles.");
                    }
                    // Only the STA touches the window. File staging is independent
                    // of the original game path, and must finish under the session lock.
                    bool open = false;
                    string symbols = (string)map.Attribute("symbols");
                    var runtime = Task.Run(() => CheckedRuntime(symbols));
                    int mounted = 0;
                    var staged = Task.Run(() => Stage(cache, map,
                        count => System.Threading.Interlocked.Add(ref mounted, count)));
                    try
                    {
                        var recipes = BetaAssets.LoadRecipes();
                        string original = Original(cache, supplied, Pick, recipes);
                        if (original == null) return 0;
                        // Use the renderer's real HWND on this same STA. A prepare
                        // pass has no UI, and verification never shows the window.
#if !RNC_PLAYER
                        if (renderer != null && renderer.GetAwaiter().GetResult() !=
                            "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780")
                            throw new InvalidDataException("Unexpected verification renderer.");
                        Environment.SetEnvironmentVariable("GTA_COLLECTION_VERIFY_DXVK", dxvk ? "1" : "0");
#endif
                        open = window != null && !install && !(test && args[3] == "prepare");
                        if (open) window(test && args[3] == "verify" ? 1 : 0);
#if RNC_STANDALONE
                        int mountCount = map.Elements("file").Count();
                        DirectBeta.Loading(DirectBeta.Step.Library, System.Threading.Volatile.Read(ref mounted), mountCount);
                        while (!staged.IsCompleted && !((IAsyncResult)staged).AsyncWaitHandle.WaitOne(15))
                            DirectBeta.Loading(DirectBeta.Step.Library, System.Threading.Volatile.Read(ref mounted), mountCount);
#endif
                        staged.GetAwaiter().GetResult();
                        Environment.SetEnvironmentVariable("GTA_COLLECTION_CLEO", runtime.GetAwaiter().GetResult());
#if RNC_STANDALONE
                        DirectBeta.Loading(DirectBeta.Step.Assets);
#endif
                        var profileArgs = PrepareProfile(args, mode, test, cache, map, profiles, original, recipes);
#if RNC_STANDALONE
                        DirectBeta.Loading(DirectBeta.Step.Profile);
#endif
                        // Only start discovery after all generated files are ready.
                        // It reads the mod library while we acquire the launch locks.
                        var reading = discover == null ? null : discover(profileArgs);
                        try
                        {
                            using (BetaAssets.TrackMounts(cache, original, recipes))
                                return play(profileArgs);
                        }
                        finally
                        {
                            if (reading != null && !reading.IsCompleted)
                                try { reading.Wait(); } catch (AggregateException) { }
                        }
                    }
                    catch (OperationCanceledException) { return 1; }
                    finally
                    {
                        try { if (open) window(3); }
                        finally
                        {
                            try { if (!staged.IsCompleted) staged.GetAwaiter().GetResult(); }
                            finally { if (!runtime.IsCompleted) runtime.GetAwaiter().GetResult(); }
                        }
                    }
                }
            }
            catch (Exception ex)
            {
                if (test || install)
                {
                    if (cache != null && Directory.Exists(cache))
                    {
                        try { File.WriteAllText(BetaAssets.CheckedPath(cache, "error.log"), ex.ToString()); }
                        catch (IOException) { }
                        catch (InvalidDataException) { }
                        catch (UnauthorizedAccessException) { }
                    }
                }
                else MessageBox.Show(SetupGuard.Describe(ex), "Race'n'Chase", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 1;
            }
        }

        static string CheckedRuntime(string symbols)
        {
            string redux = BetaAssets.CheckedPath(Root, "cleo_redux64.asi");
            if (!File.Exists(redux)) return null;
            if (Hash(redux) != "8a43adb99c0da24c25003c0998798fee6756631fcb4e9a1118eb19eac47c64bb" ||
                Hash(BetaAssets.CheckedPath(Root, "re3.pdb")) != symbols)
                throw new InvalidDataException("CLEO Redux needs the matching x64 runtime and re3.pdb.");
            return redux;
        }

        static string[] PrepareProfile(string[] args, string mode, bool test, string cache,
                                       XElement map, string profiles, string original, XElement recipes)
        {
            string ini = BetaAssets.CheckedPath(profiles, "Beta.ini");
            // An interrupted December tester setup left its untouched default preset behind.
            // Preserve settings whenever the user has edited them.
            if (mode != "--alpha") RaceControl.ImportBeta(Root, ini);
            BetaAssets.Build(cache, original, cache, Root, recipes);
            string profile = mode == "--alpha" ? "GTA 2000" : mode == "--stock" ? "Clean re3" :
                mode == "--demo" ? "GTA III Beta" : "GTA III Beta Story";
            var profileArgs = new List<string> { "-modprof", profile };
            if (test && args[3] == "prepare") profileArgs.Add("--prepare-only");
            else if (args.Length == 2 && args[1] == "--prepare-only") profileArgs.Add("--prepare-only");
#if !RNC_PLAYER
            else if (test && args[3] == "verify") profileArgs.Add("--verify-beta");
#endif

            Environment.SetEnvironmentVariable("GTA_COLLECTION_ORIGINAL", original);
            Environment.SetEnvironmentVariable("RNC_MOD_PROFILE", profile);
            return profileArgs.ToArray();
        }
    }
}
