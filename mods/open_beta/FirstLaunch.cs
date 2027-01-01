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
        static readonly Lazy<string[][]> Registry = new Lazy<string[][]>(() => {
            string file = BetaAssets.CheckedPath(Root, "engine/profiles/launcher.tsv");
            if (!File.Exists(file) || new FileInfo(file).Length > 2097152)
                throw new InvalidDataException("Missing or oversized profile catalog.");
            return File.ReadLines(file).Select(line => line.Split('\t')).ToArray();
        });
        static readonly Lazy<string[][]> Routes = new Lazy<string[][]>(() => {
            var profiles = new HashSet<string>(Registry.Value.Where(r => r.Length == 7 && r[0] == "edition" &&
                r[2] == "re3").Select(r => r[1]));
            var args = new HashSet<string>();
            var links = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var rows = Registry.Value.Where(r => r[0] == "route").ToArray();
            foreach (var r in rows)
                if (r.Length != 5 || !System.Text.RegularExpressions.Regex.IsMatch(r[1], @"\A--[a-z][a-z0-9-]*\z") ||
                    !args.Add(r[1]) || !profiles.Contains(r[2]) || (r[4] != "0" && r[4] != "1") ||
                    (r[3] != "-" && (!links.Add(r[3]) ||
                     !System.Text.RegularExpressions.Regex.IsMatch(r[3], @"\A[A-Za-z0-9][A-Za-z0-9 _'-]{0,78}\.lnk\z"))))
                    throw new InvalidDataException("Invalid launcher route.");
            return rows;
        });
        static IEnumerable<string[]> Shortcuts { get { return Routes.Value.Where(r => r[3] != "-"); } }
        static IEnumerable<string> Modes { get { return Routes.Value.Select(r => r[1]); } }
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
            // Explorer caches an absolute icon path. Refresh only managed shortcuts.
            try
            {
                dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                string exe = Path.Combine(Root, "rnc.exe");
                foreach (var route in Shortcuts)
                {
                    string path = BetaAssets.CheckedPath(Root, route[3]);
                    if (!File.Exists(path)) continue;
                    dynamic link = shell.CreateShortcut(path);
                    string icon = exe + "," + route[4];
                    if (link.Arguments != route[1] || (link.IconLocation == icon && link.TargetPath == exe)) continue;
                    link.TargetPath = exe;
                    link.IconLocation = icon;
                    link.Save();
                }
            }
            catch (COMException) { } // Read-only package or shell automation unavailable.
            catch (UnauthorizedAccessException) { }
        }

        static HashSet<string> LinkStamps()
        {
            var result = new HashSet<string>();
            foreach (string link in Shortcuts.Select(r => r[3]))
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

        static readonly Lazy<HashSet<string>> ReservedFolders = new Lazy<HashSet<string>>(() => {
            var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "shared" };
            foreach (var row in Registry.Value)
                if ((row.Length == 7 && row[0] == "edition") ||
                    (row.Length == 2 && row[0] == "reserved-folder")) names.Add(row[1]);
            return names;
        });

        static bool InternalFolder(string name)
        {
            return ReservedFolders.Value.Contains(name);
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
                    // Program dependencies live beside rnc.exe, never in the data cache.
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

        static bool BetaProfile(string mode)
        {
            return Routes.Value.Any(route => route[1] == mode && route[4] == "1");
        }

        static string Pick(string reason)
        {
            // FolderBrowserDialog clips long descriptions on some Windows versions.
            if (reason.Length != 0 && MessageBox.Show(reason, "Check your GTA III folder",
                MessageBoxButtons.RetryCancel, MessageBoxIcon.Information) != DialogResult.Retry) return null;
            using (var picker = new FolderBrowserDialog())
            {
                picker.Description = "Choose classic PC GTA III or clean re3 game data (models, data and anim). GTA3.exe is optional.";
                picker.ShowNewFolderButton = false;
                return picker.ShowDialog() == DialogResult.OK ? picker.SelectedPath : null;
            }
        }

        // Markers locate a candidate. ValidateImport still checks the game data.
        internal static readonly string[] GameMarkers = { "models/gta3.img", "models/gta3.dir", "data/gta3.dat", "anim/ped.ifp" };

        static bool GameCandidate(DirectoryInfo folder)
        {
            try
            {
                if ((File.GetAttributes(folder.FullName) & FileAttributes.ReparsePoint) != 0) return false;
                foreach (string marker in GameMarkers)
                    if (!File.Exists(BetaAssets.CheckedPath(folder.FullName, marker))) return false;
                return true;
            }
            catch (InvalidDataException) { return false; }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }

        static bool Searchable(DirectoryInfo folder)
        {
            if (folder.Parent == null || folder.FullName.StartsWith(@"\\", StringComparison.Ordinal))
                return false;
            foreach (var location in new[] { Environment.SpecialFolder.Windows, Environment.SpecialFolder.System,
                Environment.SpecialFolder.ProgramFiles, Environment.SpecialFolder.ProgramFilesX86,
                Environment.SpecialFolder.UserProfile, Environment.SpecialFolder.DesktopDirectory,
                Environment.SpecialFolder.MyDocuments, Environment.SpecialFolder.LocalApplicationData,
                Environment.SpecialFolder.ApplicationData, Environment.SpecialFolder.CommonApplicationData })
                if (String.Equals(folder.FullName.TrimEnd('\\'), Environment.GetFolderPath(location), StringComparison.OrdinalIgnoreCase))
                    return false;
            return new DriveInfo(folder.Root.FullName).DriveType != DriveType.Network;
        }

        static bool LinkedPath(DirectoryInfo folder)
        {
            for (; folder.Parent != null; folder = folder.Parent)
                if ((folder.Attributes & FileAttributes.ReparsePoint) != 0) return true;
            return false;
        }

        static string AdjacentGame()
        {
            // FulGerNet Beta III v0.3.0 setup names. Probe these exact siblings
            // only on first use. Multiple candidates require a manual choice.
            var package = new DirectoryInfo(Root);
            var parent = package.Parent;
            try
            {
                if (parent == null || !Searchable(parent) || LinkedPath(package)) return null;
                string found = null;
                foreach (string name in new[] { "gta3pcdata", "gta3pc", "gta3", "re3" })
                {
                    if (String.Equals(name, package.Name, StringComparison.OrdinalIgnoreCase)) continue;
                    var child = new DirectoryInfo(Path.Combine(parent.FullName, name));
                    if (!GameCandidate(child)) continue;
                    if (found != null) return null;
                    found = child.FullName;
                }
                return found;
            }
            catch (IOException) { return null; }
            catch (UnauthorizedAccessException) { return null; }
        }

        static string ResolvePickedFolder(string path)
        {
            var folder = new DirectoryInfo(path);
            if (folder.Parent == null) return path;
            // A junction above an ordinary-looking selection can also redirect the search.
            if (LinkedPath(folder.Parent))
                throw new InvalidDataException("This path contains a folder link. Choose the actual GTA III folder.");
            // An unrelated directory named "data" or "models" is common
            // in a library. Only actual game files identify a partial install.
            if (GameMarkers.Any(file => File.Exists(BetaAssets.CheckedPath(path, file))) ||
                File.Exists(BetaAssets.CheckedPath(path, "data/main.scm"))) return path;
            if (Searchable(folder.Parent) && GameCandidate(folder.Parent)) return folder.Parent.FullName;
            if (!Searchable(folder)) return path;
            string found = null;
            foreach (var child in folder.EnumerateDirectories())
            {
                if (!GameCandidate(child)) continue;
                if (found != null)
                    throw new InvalidDataException("More than one GTA III installation found. Select the one you want to use.");
                found = child.FullName;
            }
            return found ?? path;
        }

        // Keep dialogs and painting on the window thread while large archives
        // are checked. Only one import can run under the session lock.
        static void CheckGame(string original, XElement recipes, string cache, XElement layout,
                              Action<int, int> progress)
        {
            if (progress == null)
            {
                BetaAssets.ValidateImport(original, recipes, cache, layout);
                return;
            }
            int done = 0, total = recipes.Elements("source").Count() + 1;
            progress(0, total);
            using (var stop = new System.Threading.CancellationTokenSource())
            {
                var check = Task.Run(() => BetaAssets.ValidateImport(original, recipes, cache, layout, () => {
                    stop.Token.ThrowIfCancellationRequested();
                    System.Threading.Interlocked.Increment(ref done);
                }));
                try
                {
                    while (!check.IsCompleted && !((IAsyncResult)check).AsyncWaitHandle.WaitOne(25))
                        progress(System.Threading.Volatile.Read(ref done), total);
                    check.GetAwaiter().GetResult();
                    progress(total, total);
                }
                finally
                {
                    if (!check.IsCompleted)
                    {
                        stop.Cancel();
                        try { check.Wait(); } catch (AggregateException) { }
                    }
                }
            }
        }

        internal static string Original(string cache, string supplied, Func<string, string> pick,
                                        XElement recipes = null, XElement layout = null,
                                        Action<int, int> progress = null)
        {
            string saved = BetaAssets.CheckedPath(cache, "profiles/GTA III.path");
            RaceControl.Ensure(Root);
            string previous = supplied == null ? RaceControl.Read(Root, "Game", "DataPath") : null;
            string original = supplied ?? previous;
            if (supplied == null && String.IsNullOrWhiteSpace(previous)) original = AdjacentGame();
            string reason = "";
            for (;;)
            {
                bool picked = String.IsNullOrWhiteSpace(original);
                if (picked)
                {
                    original = pick(reason);
                    if (original == null) return null;
                }
                bool checkingFolder = true;
                try
                {
                    original = Path.GetFullPath(original.Trim().Trim('"'));
                    var attributes = File.GetAttributes(original);
                    if ((attributes & FileAttributes.ReparsePoint) != 0)
                        throw new InvalidDataException("This folder is a link. Choose the actual GTA III folder.");
                    if ((attributes & FileAttributes.Directory) == 0)
                    {
                        // A configured executable is only a path hint. Never run or copy it.
                        var folder = Directory.GetParent(original);
                        if (!String.Equals(Path.GetExtension(original), ".exe", StringComparison.OrdinalIgnoreCase) ||
                            folder == null || LinkedPath(folder) || !GameCandidate(folder))
                            throw new InvalidDataException("Choose the classic GTA III or clean re3 folder containing models, data and anim.");
                        original = folder.FullName;
                    }
                    else if (picked) original = ResolvePickedFolder(original);
                    string data = original.TrimEnd('\\') + "\\";
                    string package = Root.TrimEnd('\\') + "\\";
                    if (data.StartsWith(package, StringComparison.OrdinalIgnoreCase) ||
                        package.StartsWith(data, StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException("Keep Race'n'Chase and original GTA III in separate folders. " +
                            "Neither folder can be inside the other.");
                    checkingFolder = false;
                    CheckGame(original, recipes, cache, layout, progress);
                    break;
                }
                catch (Exception ex)
                {
                    if (supplied != null) throw;
                    if (ex is InvalidDataException) reason = SetupGuard.Describe(ex);
                    else if (!checkingFolder) throw;
                    else if (ex is DirectoryNotFoundException || ex is FileNotFoundException)
                        reason = "The GTA III folder could not be found. Select its current location.";
                    else if (ex is PathTooLongException || ex is ArgumentException || ex is NotSupportedException)
                        reason = "The GTA III folder path is invalid or too long. Choose a shorter valid path.";
                    else if (ex is IOException || ex is UnauthorizedAccessException)
                        reason = SetupGuard.Describe(new IOException("Cannot read the GTA III folder. Check file access.", ex));
                    else throw;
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
            return CacheFor(TestMode(args));
        }

        static string CacheFor(bool test)
        {
            return test ? BetaAssets.CheckedPath(Root, ".test") :
                BetaAssets.CheckedPath(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                       "Race-n-Chase/Open Beta");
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
                if ((!Modes.Contains(mode) && mode != "--preset" && mode != "--stock") || (args.Length > 1 && !install && !test && !(session && args.Length == 2)) ||
                    (test && !new[] { "play", "verify", "prepare" }.Contains(args[3])))
                    throw new ArgumentException("Open rnc.exe or use --preset followed by the preset name.");
                cache = CacheFor(test);
                Directory.CreateDirectory(cache);
                Plain(cache);
                BetaAssets.CheckedPath(cache, "session.lock");
                // This STA owns the session from validation through game exit.
                // Keep the lock across both phases, even on a direct launch.
                string engine = BetaAssets.CheckedPath(Root, "rnc.exe");
                using (SetupGuard.OpenSession(cache))
                using (var pendingRecipes = new PendingRecipes(BetaAssets.LoadRecipes))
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
                    // A pack update can change the revision without replacing the engine.
                    Environment.SetEnvironmentVariable("GTA_COLLECTION_RELEASE", (string)map.Attribute("release"));
                    if (!session && !test && !install) RefreshIcons(cache);
                    string profiles = BetaAssets.CheckedPath(cache, "profiles");
                    Directory.CreateDirectory(profiles);
                    if (name != null) mode = RaceControl.Select(Root, name);
                    // Named presets may also use Clean re3 as their base.
                    Environment.SetEnvironmentVariable("RNC_CLASSIC_VIEW", mode == "--stock" && name == null ? "1" : "0");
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
                        // Verify the renderer before creating its window. Use the
                        // resolved preset for the very first paint, including retries.
#if !RNC_PLAYER
                        if (renderer != null && renderer.GetAwaiter().GetResult() !=
                            "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780")
                            throw new InvalidDataException("Unexpected verification renderer.");
                        Environment.SetEnvironmentVariable("GTA_COLLECTION_VERIFY_DXVK", dxvk ? "1" : "0");
#endif
                        open = window != null && !install && !(test && args[3] == "prepare");
                        Action<int, int> progress = null;
                        if (open)
                        {
                            window((BetaProfile(mode) ? 4 : 0) | (test && args[3] == "verify" ? 1 : 0));
#if RNC_STANDALONE
                            progress = (done, total) => DirectBeta.Loading(DirectBeta.Step.Original, done, total);
#endif
                        }
                        var recipes = pendingRecipes.Finish();
                        string original = Original(cache, supplied, Pick, recipes, map, progress);
                        if (original == null) return 0;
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

        // Decompress and parse the recipes while the owner checks the layout
        // and binaries. Only the owner may validate an import or stage assets.
        internal sealed class PendingRecipes : IDisposable
        {
            Task<XElement> read;

            internal PendingRecipes(Func<XElement> load) { read = Task.Run(load); }

            internal XElement Finish()
            {
                var recipes = read.GetAwaiter().GetResult();
                read = null;
                return recipes;
            }

            public void Dispose()
            {
                // A failed layout check still owns the session. Drain the read
                // before releasing its lock and preserve the original error.
                if (read != null)
                    try { read.Wait(); } catch (AggregateException) { }
            }
        }

        static string CheckedRuntime(string symbols)
        {
            string redux = BetaAssets.CheckedPath(Root, "cleo_redux64.asi");
            if (!File.Exists(redux)) return null;
            if (Hash(redux) != "8a43adb99c0da24c25003c0998798fee6756631fcb4e9a1118eb19eac47c64bb" ||
                Hash(BetaAssets.CheckedPath(Root, "re3.pdb")) != symbols)
                throw new InvalidDataException("CLEO Redux needs the matching x64 runtime and re3.pdb.");
            // Empty directories are absent from ZIP releases. The original text
            // loader scans this path even before the first script is installed.
            Directory.CreateDirectory(BetaAssets.CheckedPath(Root, "cleo/cleo_text"));
            return redux;
        }

        static string[] PrepareProfile(string[] args, string mode, bool test, string cache,
                                       XElement map, string profiles, string original, XElement recipes)
        {
            string ini = BetaAssets.CheckedPath(profiles, "Beta.ini");
            // An interrupted December tester setup left its untouched default preset behind.
            // Preserve settings whenever the user has edited them.
            RaceControl.ImportBeta(Root, ini);
            BetaAssets.Build(cache, original, cache, Root, recipes);
            string profile = Routes.Value.Single(row => row[1] == mode)[2];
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
