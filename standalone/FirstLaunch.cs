// Called on the engine's profile STA. The game owns the process and session lifetime.
using System;
using System.Collections.Generic;
using System.IO;
using System.Diagnostics;
using System.IO.Compression;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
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

        static void Mount(FileInfo source, FileInfo target, string expected)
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

        internal static void Stage(string cache, XElement map)
        {
            // Optional code stays with the mod in the installed library. Never
            // let stale cache contents reactivate a removed provider.
            MissingPlugins.Clear();
            var nativeFiles = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            const string pixel = "modloader/PixelGFX/PixelGFX.asi";
            if (map.Elements("file").Any(row => (string)row.Attribute("src") == pixel) &&
                !File.Exists(BetaAssets.CheckedPath(Root, pixel))) MissingPlugins.Add("pixelgfx");
            foreach (var plugin in map.Elements("native"))
            {
                string path = BetaAssets.CheckedPath(Root, (string)plugin.Attribute("path"));
                nativeFiles.Add(path);
                if (!File.Exists(path)) MissingPlugins.Add((string)plugin.Attribute("id"));
                else if (!String.Equals(Hash(path), (string)plugin.Attribute("sha"), StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("Unverified program file " + path);
            }
            var packageFiles = new BetaAssets.LayoutFiles(Root, true);
            var cacheFiles = new BetaAssets.LayoutFiles(cache, true);
            foreach (XElement dir in map.Elements("directory"))
                cacheFiles.EnsureDirectory((string)dir.Attribute("path"));
            string registrations = BetaAssets.CheckedPath(cache, "verified-registrations.txt");
            var previous = File.Exists(registrations) ? new HashSet<string>(File.ReadAllLines(registrations)) : new HashSet<string>();
            var current = new HashSet<string>();
            foreach (XElement item in map.Elements("metadata"))
            {
                string path = (string)item.Attribute("path");
                if (!new[] { "mod.xml", "collection-pack.xml", "bundled-mods.xml", "original-files.xml" }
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
            foreach (XElement file in map.Elements("file"))
            {
#if RNC_STANDALONE
                DirectBeta.PumpStartup();
#endif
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
                Mount(source, cacheFiles.Resolve((string)file.Attribute("path")), expected);
            }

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
            int offset = args.Length == 0 || args[0] == "--test" ? 0 : args[0] == "--preset" ? 2 : 1;
            return args.Length == offset + 3 && (args[offset] == "--test" ||
                (args[offset] == "--session" && args[offset + 1] == "--test"));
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

        public static int Run(string[] args, Func<string[], int> play, Action<int> window = null)
        {
            Directory.SetCurrentDirectory(Root);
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
            string cache = null;
            try
            {
                if (mode == "--icons" && args.Length == 1) { SetIcons(); return 0; }
                if (mode == "--preset") RaceControl.CheckName(name);
                if ((!Modes.Contains(mode) && mode != "--preset" && mode != "--stock") || (args.Length > 1 && !test && !(session && args.Length == 2)) ||
                    (test && !new[] { "play", "verify", "prepare" }.Contains(args[3])))
                    throw new ArgumentException("Open re3.exe or use --preset followed by the preset name.");
                cache = CacheFor(test);
                Directory.CreateDirectory(cache);
                Plain(cache);
                BetaAssets.CheckedPath(cache, "session.lock");
                // Only the session owns the gameplay lock. Never inherit a handle
                // to it or hold it in the parent while waiting for the game.
                string engine = BetaAssets.CheckedPath(Root, "re3.exe");
                using (SetupGuard.OpenSession(cache))
                {
                    XElement map;
                    using (var stream = File.OpenRead(BetaAssets.CheckedPath(Root, "modloader/.data/layout.gz")))
                    using (var inflater = new GZipStream(stream, CompressionMode.Decompress))
                        map = XElement.Load(inflater);
                    if (Hash(BetaAssets.CheckedPath(Root, "modloader/.data/Flac.dll")) != (string)map.Attribute("decoder"))
                        throw new InvalidDataException("The audio decoder does not match this build.");
                    SetupGuard.CheckEngine(engine, (string)map.Attribute("player"), Hash);
                    if (!session && !test) RefreshIcons(cache);
                    if (session)
                    {
                        // Only the child consumes game data. Import and reconstruction
                        // share a single recipe snapshot and the locked install receipts.
                        string profiles = BetaAssets.CheckedPath(cache, "profiles");
                        Directory.CreateDirectory(profiles);
                        if (name != null) mode = RaceControl.Select(Root, name);
                        string supplied = test ? Environment.GetEnvironmentVariable("RNC_TEST_ORIGINAL") ??
                            File.ReadAllText(BetaAssets.CheckedPath(profiles, "GTA III.path")).Trim() : null;
                        var recipes = BetaAssets.LoadRecipes();
                        string original = Original(cache, supplied, Pick, recipes);
                        if (original == null) return 0;
                        // Use the renderer's real HWND on this same STA. A prepare
                        // pass has no UI, and verification never shows the window.
                        bool open = window != null && !(test && args[3] == "prepare");
                        try
                        {
                            if (open) window(test && args[3] == "verify" ? 1 : 0);
                            return PlaySession(args, play, mode, test, cache, map, profiles, original, recipes);
                        }
                        catch (OperationCanceledException) { return 1; }
                        finally { if (open) window(3); }
                    }
                }

                // All profiles start the same game executable, including Classic.
                // Keep user-supplied paths out of the command line.
                string command = mode == "--preset" ? "--preset \"" + name + "\"" : mode;
                var start = new ProcessStartInfo(engine, command + " --session" + (test ? " --test " + args[3] : "")) {
                    WorkingDirectory = Root, UseShellExecute = false
                };
                if (test) start.EnvironmentVariables["RNC_TEST_ORIGINAL"] = Path.GetFullPath(args[2]);
                using (var game = Process.Start(start))
                {
                    game.WaitForExit();
                    return game.ExitCode;
                }
            }
            catch (Exception ex)
            {
                if (test)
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

        static int PlaySession(string[] args, Func<string[], int> play, string mode, bool test,
                               string cache, XElement map, string profiles, string original, XElement recipes)
        {
            string ini = BetaAssets.CheckedPath(profiles, "Beta.ini");
            // An interrupted December tester setup left its untouched default preset behind.
            // Preserve settings whenever the user has edited them.
            RaceControl.ImportBeta(Root, ini);
            Stage(cache, map);
            BetaAssets.Build(cache, original, cache, Root, recipes);
            string profile = mode == "--stock" ? "Clean re3" :
                mode == "--demo" ? "GTA III Beta" : "GTA III Beta Story";
            var profileArgs = new List<string> { "-modprof", profile };
            if (test && args[3] == "prepare") profileArgs.Add("--prepare-only");
            else if (test && args[3] == "verify") profileArgs.Add("--verify-beta");
            Environment.SetEnvironmentVariable("GTA_COLLECTION_ORIGINAL", original);
            Environment.SetEnvironmentVariable("RNC_MOD_PROFILE", profile);
            // Native D3D9 can fail to open an adapter on an unswitched desktop.
            // Permit only the reviewed x64 translator for hidden verification.
            bool dxvk = test && args[3] == "verify" && Environment.GetEnvironmentVariable("RNC_VERIFY_DXVK") == "1";
            if (dxvk && Hash(BetaAssets.CheckedPath(Root, "renderers/vulkan/d3d9.dll")) !=
                "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780")
                throw new InvalidDataException("Unexpected verification renderer.");
            Environment.SetEnvironmentVariable("GTA_COLLECTION_VERIFY_DXVK", dxvk ? "1" : "0");
            string redux = BetaAssets.CheckedPath(Root, "cleo_redux64.asi");
            if (File.Exists(redux))
            {
                if (Hash(redux) != "8a43adb99c0da24c25003c0998798fee6756631fcb4e9a1118eb19eac47c64bb" ||
                    Hash(BetaAssets.CheckedPath(Root, "re3.pdb")) != (string)map.Attribute("symbols"))
                    throw new InvalidDataException("CLEO Redux needs the matching x64 runtime and re3.pdb.");
            }
            Environment.SetEnvironmentVariable("GTA_COLLECTION_CLEO", File.Exists(redux) ? redux : null);
            using (BetaAssets.TrackMounts(cache, original, recipes))
                return play(profileArgs.ToArray());
        }
    }
}
