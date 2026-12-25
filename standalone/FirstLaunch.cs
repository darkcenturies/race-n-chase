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

        static void Mount(string source, string target, string expected)
        {
            Plain(source);
            bool binary = new[] { ".dll", ".exe", ".asi" }.Contains(Path.GetExtension(source).ToLowerInvariant());
            if (binary && (expected == null || Hash(source) != expected))
                throw new InvalidDataException("Unverified program file " + source);
            Directory.CreateDirectory(Path.GetDirectoryName(target));
            if (File.Exists(target))
            {
                Plain(target);
                if (new FileInfo(target).Length == new FileInfo(source).Length &&
                    File.GetLastWriteTimeUtc(target) == File.GetLastWriteTimeUtc(source) &&
                    (!binary || Hash(target) == expected)) return;
                File.Delete(target);
            }
            if (!CreateHardLink(target, source, IntPtr.Zero)) File.Copy(source, target);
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
            foreach (XElement file in map.Elements("file"))
            {
                string relative = (string)file.Attribute("src");
                string source = BetaAssets.CheckedPath(Root, relative);
                string expected = (string)file.Attribute("sha");
                if (!relative.Contains("/"))
                {
                    // Program dependencies live beside re3.exe, never in the data cache.
                    if (Hash(source) != expected) throw new InvalidDataException("Unverified program file " + source);
                    continue;
                }
                Mount(source, BetaAssets.CheckedPath(cache, (string)file.Attribute("path")), expected);
            }

            var reserved = new HashSet<string>(map.Elements("mod").Select(m => (string)m.Attribute("name")),
                                               StringComparer.OrdinalIgnoreCase);
            string library = BetaAssets.CheckedPath(cache, "modloader");
            var owned = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            Plain(Mods);
            foreach (string dir in Directory.GetDirectories(Mods))
            {
                string name = Path.GetFileName(dir);
                if (name.StartsWith(".") || reserved.Contains(name)) continue;
                if (InternalFolder(name)) throw new IOException("Choose a different add-on name for " + name);
                foreach (string file in LooseFiles(dir))
                {
                    string rel = file.Substring(Mods.Length + 1);
                    Mount(file, BetaAssets.CheckedPath(library, rel.Replace('\\', '/')), null);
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

        static string ReadPath(string ini)
        {
            if (!File.Exists(ini)) return null;
            bool game = false;
            foreach (var raw in File.ReadLines(ini))
            {
                string line = raw.Trim();
                if (line.StartsWith("[")) game = line.Equals("[Game]", StringComparison.OrdinalIgnoreCase);
                if (game && line.StartsWith("DataPath=", StringComparison.OrdinalIgnoreCase))
                    return line.Substring(9).Trim();
            }
            return null;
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

        internal static string Original(string cache, string supplied, Func<string, string> pick)
        {
            string saved = BetaAssets.CheckedPath(cache, "profiles/GTA III.path");
            string ini = BetaAssets.CheckedPath(Root, "re3betamod.ini");
            string previous = supplied == null ? ReadPath(ini) : null;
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
                    BetaAssets.ValidateImport(original);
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
            {
                var lines = File.Exists(ini) ? File.ReadAllLines(ini).ToList() : new List<string>();
                int game = lines.FindIndex(line => line.Trim().Equals("[Game]", StringComparison.OrdinalIgnoreCase));
                if (game < 0) { game = lines.Count; lines.Add("[Game]"); }
                int index = game + 1;
                while (index < lines.Count && !lines[index].TrimStart().StartsWith("[") &&
                       !lines[index].TrimStart().StartsWith("DataPath=", StringComparison.OrdinalIgnoreCase)) index++;
                if (index < lines.Count && !lines[index].TrimStart().StartsWith("[")) lines.RemoveAt(index);
                lines.Insert(index, "DataPath=" + original);
                string pending = ini + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try
                {
                    File.WriteAllLines(pending, lines, new UTF8Encoding(false));
                    if (File.Exists(ini)) File.Replace(pending, ini, null);
                    else File.Move(pending, ini);
                }
                finally { if (File.Exists(pending)) File.Delete(pending); }
            }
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
            if (TestMode(args)) return BetaAssets.CheckedPath(Root, ".test");
            // Keep saves, settings and generated files with this install, the
            // way PortableGTA and a portable GTA III folder keep userfiles.
            string folder = BetaAssets.CheckedPath(Root, "Open Beta");
            MigrateLocalAppData(folder);
            return folder;
        }

        // PortableGTA keeps userfiles beside the executable for the whole run.
        // Classic, the E3 shortcut and Story each keep a separate folder there.
        internal static string UserFiles(string edition, string variant)
        {
            string[] args = Environment.GetCommandLineArgs().Skip(1).ToArray();
            string parent = TestMode(args) ? Cache(args) : Root.TrimEnd('\\', '/');
            string name = edition == "GTA III Beta" ? "userfiles E3" :
                edition == "GTA III Beta Story" ? "userfiles Story" : "userfiles";
            if (!String.IsNullOrEmpty(variant) &&
                !String.Equals(variant, "classic", StringComparison.OrdinalIgnoreCase))
                name += " " + variant;
            string folder = BetaAssets.CheckedPath(parent, name);
            if (System.Text.Encoding.Default.GetByteCount(folder) >= 220)
                throw new InvalidOperationException("The save folder needs a shorter install path. Move Race'n'Chase closer to the drive root.");
            return folder;
        }

        internal static string UserFilesForProfile(string editionFolder, string variant)
        {
            return UserFiles(Path.GetFileName(editionFolder.TrimEnd('\\', '/')), variant);
        }

        static string LocalAppDataCache()
        {
            string local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            return String.IsNullOrEmpty(local) ? null :
                Path.Combine(local, "Race-n-Chase", "Open Beta");
        }

        static void CopyMissing(string source, string target)
        {
            CopyMissing(source, target, false);
        }

        internal static void CopyMissing(string source, string target, bool skipUserFiles)
        {
            if (!Directory.Exists(source)) return;
            Plain(source);
            Directory.CreateDirectory(target);
            foreach (string directory in Directory.GetDirectories(source))
            {
                if (skipUserFiles && String.Equals(Path.GetFileName(directory), "userfiles", StringComparison.OrdinalIgnoreCase))
                    continue;
                CopyMissing(directory, Path.Combine(target, Path.GetFileName(directory)), skipUserFiles);
            }
            foreach (string file in Directory.GetFiles(source))
            {
                Plain(file);
                string destination = Path.Combine(target, Path.GetFileName(file));
                if (!File.Exists(destination) && !Directory.Exists(destination))
                    File.Copy(file, destination);
            }
        }

        static string UniqueFolder(string parent, string name)
        {
            Directory.CreateDirectory(parent);
            string path = Path.Combine(parent, name);
            if (!Directory.Exists(path) && !File.Exists(path)) return path;
            return Path.Combine(parent, name + "-" + Guid.NewGuid().ToString("N"));
        }

        static void CarrySession(string sourceRoot, string destinationRoot, string sessionRelative, string edition)
        {
            string session = Path.Combine(sourceRoot, sessionRelative);
            string saves = Path.Combine(session, "userfiles");
            if (!Directory.Exists(saves)) return;
            Plain(session);
            Plain(saves);
            string editionFolder = Path.Combine(destinationRoot, "profiles", edition);
            Directory.CreateDirectory(editionFolder);
            string variant = "classic";
            string marker = Path.Combine(session, BetaSession.Owner);
            if (File.Exists(marker))
            {
                string[] lines = File.ReadAllLines(marker);
                if (lines.Length >= 2 && System.Text.RegularExpressions.Regex.IsMatch(lines[1], @"\A[a-zA-Z0-9_-]+\z"))
                    variant = lines[1];
            }
            else
            {
                string[] variants = Directory.GetDirectories(editionFolder)
                    .Select(Path.GetFileName).ToArray();
                if (variants.Length == 1) variant = variants[0];
                else if (variants.Length > 1 && !variants.Contains("classic", StringComparer.OrdinalIgnoreCase))
                {
                    CopyMissing(saves, UniqueFolder(Path.Combine(destinationRoot, "Recovered"),
                        Path.GetFileName(session) + "-migrated"));
                    return;
                }
            }
            string target = UserFiles(edition, variant);
            CopyMissing(saves, target);
            string profile = Path.Combine(editionFolder, variant);
            Directory.CreateDirectory(profile);
            string ini = Path.Combine(session, "re3.ini");
            string destIni = Path.Combine(profile, "re3.ini");
            if (File.Exists(ini) && !File.Exists(destIni))
            {
                Plain(ini);
                File.Copy(ini, destIni);
            }
        }

        static void CarryProfileSaves(string profiles, string edition)
        {
            string folder = Path.Combine(profiles, edition);
            if (!Directory.Exists(folder)) return;
            Plain(folder);
            foreach (string variantFolder in Directory.GetDirectories(folder))
            {
                string variant = Path.GetFileName(variantFolder);
                string saves = Path.Combine(variantFolder, "userfiles");
                if (!Directory.Exists(saves)) continue;
                string target = UserFiles(edition, variant);
                if (!Directory.Exists(target) && !File.Exists(target))
                    CopyMissing(saves, target);
            }
        }

        // Copy once. Leave the LocalAppData originals in place so a failed
        // first launch cannot lose the only remaining saves.
        static void MigrateLocalAppData(string destination)
        {
            string marker = Path.Combine(destination, ".migrated-localappdata");
            Directory.CreateDirectory(destination);
            // An earlier beside-the-install layout kept userfiles under Open Beta profiles.
            CarryProfileSaves(Path.Combine(destination, "profiles"), "Clean re3");
            CarryProfileSaves(Path.Combine(destination, "profiles"), "GTA III Beta");
            CarryProfileSaves(Path.Combine(destination, "profiles"), "GTA III Beta Story");
            if (File.Exists(marker)) return;
            string source = LocalAppDataCache();
            if (source == null || !Directory.Exists(source)) return;
            if (String.Equals(Path.GetFullPath(source), Path.GetFullPath(destination),
                              StringComparison.OrdinalIgnoreCase)) return;
            Plain(source);
            CopyMissing(Path.Combine(source, "profiles"), Path.Combine(destination, "profiles"), true);
            CarryProfileSaves(Path.Combine(source, "profiles"), "Clean re3");
            CarryProfileSaves(Path.Combine(source, "profiles"), "GTA III Beta");
            CarryProfileSaves(Path.Combine(source, "profiles"), "GTA III Beta Story");
            CarrySession(source, destination, Path.Combine(".play", "re3"), "Clean re3");
            CarrySession(source, destination, Path.Combine(".cache", "Beta", "Demo"), "GTA III Beta");
            CarrySession(source, destination, Path.Combine(".cache", "Beta", "Story"), "GTA III Beta Story");
            File.WriteAllText(marker,
                "Copied saves and settings from " + source + Environment.NewLine +
                "Original LocalAppData files were left in place." + Environment.NewLine);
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
                    string profiles = BetaAssets.CheckedPath(cache, "profiles");
                    Directory.CreateDirectory(profiles);
                    string supplied = test ? (session ? File.ReadAllText(
                        BetaAssets.CheckedPath(profiles, "GTA III.path")).Trim() : args[2]) : null;
                    string original = Original(cache, supplied, Pick);
                    if (original == null) return 0;
                    if (session)
                        return PlaySession(args, play, mode, test, cache, map, profiles, original);
                }

                // All profiles start the same game executable, including Classic.
                // Only fixed mode and test tokens cross the process boundary.
                var start = new ProcessStartInfo(engine, mode + " --session" + (test ? " --test " + args[3] : "")) {
                    WorkingDirectory = Root, UseShellExecute = false
                };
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
                               string cache, XElement map, string profiles, string original)
        {
            string ini = BetaAssets.CheckedPath(profiles, "Beta.ini");
            // An interrupted December tester setup left its untouched default preset behind.
            // Preserve settings whenever the user has edited them.
            if (!File.Exists(ini) ||
                Hash(ini) == "9b8aa2772cee02611dbc1cedecc169d65ab3942b5d096d7e5102cda921a7c4c1" ||
                Hash(ini) == "1f7b14159bbc361920225f9f023744b9d61c884ac959ce8b93f9ba7c4962d226")
                File.Copy(BetaAssets.CheckedPath(Root, "modloader/modloader.ini"), ini, true);
            Stage(cache, map);
            BetaAssets.Build(cache, original, cache, Root);
            string profile = mode == "--stock" ? "Clean re3" :
                mode == "--demo" ? "GTA III Beta" : "GTA III Beta Story";
            var profileArgs = new List<string> { "-modprof", profile };
            if (test && args[3] == "prepare") profileArgs.Add("--prepare-only");
            else if (test && args[3] == "verify" && mode != "--stock") profileArgs.Add("--verify-beta");
            return play(profileArgs.ToArray());
        }
    }
}
