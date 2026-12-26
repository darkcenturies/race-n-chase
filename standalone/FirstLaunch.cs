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
        static readonly string[] Links = { "Race'n'Chase.lnk", "GTA III Beta Demo.lnk", "GTA III Beta.lnk" };
        static readonly string[] Modes = { "--stock", "--demo", "--story" };

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern bool CreateHardLink(string link, string existing, IntPtr reserved);

        static string Hash(string path)
        {
            using (var file = File.OpenRead(path))
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").ToLowerInvariant();
        }

        static void SetIcons()
        {
            // Explorer caches an absolute icon path. Refresh only our three local links.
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

        static void Plain(string path)
        {
            if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Unexpected linked path " + path);
        }

        static void Mount(FileInfo source, FileInfo target, string expected)
        {
            bool binary = new[] { ".dll", ".exe", ".asi", ".val" }.Contains(source.Extension.ToLowerInvariant());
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
            foreach (XElement dir in map.Elements("directory"))
                Directory.CreateDirectory(BetaAssets.CheckedPath(cache, (string)dir.Attribute("path")));
            var packageFiles = new BetaAssets.LayoutFiles(Root);
            var cacheFiles = new BetaAssets.LayoutFiles(cache);
            foreach (XElement file in map.Elements("file"))
            {
                string relative = (string)file.Attribute("src");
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
                    string rel = file.Substring(Mods.Length + 1);
                    string path = rel.Replace('\\', '/');
                    Mount(looseFiles.Resolve(path), addOns.Resolve(path), null);
                    owned.Add(rel);
                }
            }
            string list = BetaAssets.CheckedPath(cache, "add-ons.txt");
            if (File.Exists(list))
                foreach (string rel in File.ReadAllLines(list))
                {
                    if (owned.Contains(rel) || Path.IsPathRooted(rel) || rel.Contains("..") || rel.Contains(":") ||
                        rel.Contains("/") || !rel.Contains("\\") || rel.StartsWith(".")) continue;
                    // The old receipt is mutable. Never let it remove a bundled mod.
                    string first = rel.Substring(0, rel.IndexOf('\\'));
                    if (InternalFolder(first) || reserved.Contains(first)) continue;
                    string path = BetaAssets.CheckedPath(library, rel.Replace('\\', '/'));
                    if (File.Exists(path)) File.Delete(path);
                }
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
                    BetaAssets.ValidateImport(original, recipes);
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
            return args.Length == 4 && (args[1] == "--test" ||
                (args[1] == "--session" && args[2] == "--test"));
        }

        public static string Cache(string[] args)
        {
            return TestMode(args) ? BetaAssets.CheckedPath(Root, ".test") :
                BetaAssets.CheckedPath(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                       "Race-n-Chase/Open Beta");
        }

        public static int Run(string[] args, Func<string[], int> play)
        {
            Directory.SetCurrentDirectory(Root);
            string mode = args.Length == 0 ? "--stock" : args[0];
            bool test = TestMode(args);
            bool session = args.Length >= 2 && args[1] == "--session";
            string cache = null;
            try
            {
                if (mode == "--icons" && args.Length == 1) { SetIcons(); return 0; }
                if (!Modes.Contains(mode) || (args.Length > 1 && !test && !(session && args.Length == 2)) ||
                    (test && !new[] { "play", "verify", "prepare" }.Contains(args[3])))
                    throw new ArgumentException("Choose a game shortcut.");
                cache = Cache(args);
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
                    if (!session && !test) SetIcons();
                    if (session)
                    {
                        // Only the child consumes game data. Validate it once per launch
                        // against the same recipe snapshot used for reconstruction.
                        string profiles = BetaAssets.CheckedPath(cache, "profiles");
                        Directory.CreateDirectory(profiles);
                        string supplied = test ? Environment.GetEnvironmentVariable("RNC_TEST_ORIGINAL") ??
                            File.ReadAllText(BetaAssets.CheckedPath(profiles, "GTA III.path")).Trim() : null;
                        var recipes = BetaAssets.LoadRecipes();
                        string original = Original(cache, supplied, Pick, recipes);
                        if (original == null) return 0;
                        return PlaySession(args, play, mode, test, cache, map, profiles, original, recipes);
                    }
                }

                // All profiles start the same game executable, including Classic.
                // Keep user-supplied paths out of the command line.
                var start = new ProcessStartInfo(engine, mode + " --session" + (test ? " --test " + args[3] : "")) {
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
            if (!File.Exists(ini) ||
                Hash(ini) == "9b8aa2772cee02611dbc1cedecc169d65ab3942b5d096d7e5102cda921a7c4c1" ||
                Hash(ini) == "1f7b14159bbc361920225f9f023744b9d61c884ac959ce8b93f9ba7c4962d226")
                File.Copy(BetaAssets.CheckedPath(Root, "modloader/modloader.ini"), ini, true);
            Stage(cache, map);
            BetaAssets.Build(cache, original, cache, Root, recipes);
            string profile = mode == "--stock" ? "Clean re3" :
                mode == "--demo" ? "GTA III Beta" : "GTA III Beta Story";
            var profileArgs = new List<string> { "-modprof", profile };
            if (test && args[3] == "prepare") profileArgs.Add("--prepare-only");
            else if (test && args[3] == "verify") profileArgs.Add("--verify-beta");
            Environment.SetEnvironmentVariable("GTA_COLLECTION_ORIGINAL", original);
            // Native D3D9 can fail to open an adapter on an unswitched desktop.
            // Permit only the reviewed x64 translator for hidden verification.
            bool dxvk = test && args[3] == "verify" && Environment.GetEnvironmentVariable("RNC_VERIFY_DXVK") == "1";
            if (dxvk && Hash(BetaAssets.CheckedPath(Root, "renderers/vulkan/d3d9.dll")) !=
                "c126316f7478eaff1ad8087702eda5930f2400187b9c8b3592219c34f6632780")
                throw new InvalidDataException("Unexpected verification renderer.");
            Environment.SetEnvironmentVariable("GTA_COLLECTION_VERIFY_DXVK", dxvk ? "1" : "0");
            return play(profileArgs.ToArray());
        }
    }
}
