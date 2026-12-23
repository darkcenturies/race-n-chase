// Standalone front end for the reviewed Windows player. No writes to the original game.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Windows.Forms;
using System.Xml.Linq;

namespace GtaCollection
{
    static class Launcher
    {
        static readonly string Root = AppDomain.CurrentDomain.BaseDirectory;
        static readonly string Mods = Path.Combine(Root, "modloader");
        static readonly string[] Links = { "Race'n'Chase (GTA III).lnk", "Open Beta - Demo.lnk", "Open Beta - Story.lnk" };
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
                string exe = Path.Combine(Root, "gta3.exe");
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
                Mount(BetaAssets.CheckedPath(Root, (string)file.Attribute("src")),
                      BetaAssets.CheckedPath(cache, (string)file.Attribute("path")),
                      (string)file.Attribute("sha"));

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

        internal static string Original(string cache, string supplied)
        {
            string saved = BetaAssets.CheckedPath(cache, "profiles/GTA III.path");
            string installed = BetaAssets.CheckedPath(Root, "GTA III");
            string original = Directory.Exists(installed) ? installed : supplied;
            if (original == null && File.Exists(saved)) original = File.ReadAllText(saved).Trim();
            if (original == null || !Directory.Exists(original))
            {
                if (supplied != null) throw new DirectoryNotFoundException(supplied);
                using (var picker = new FolderBrowserDialog())
                {
                    picker.Description = "Select classic PC GTA III. Setup will copy its game data into Race'n'Chase.";
                    picker.ShowNewFolderButton = false;
                    if (picker.ShowDialog() != DialogResult.OK) return null;
                    original = picker.SelectedPath;
                }
            }
            original = RetailData.Import(Root, original);
            if (!File.Exists(saved) || File.ReadAllText(saved).Trim() != original)
                File.WriteAllText(saved, original + Environment.NewLine);
            return original;
        }

        [STAThread]
        static int Main(string[] args)
        {
            Directory.SetCurrentDirectory(Root);
            string mode = args.Length == 0 ? "--stock" : args[0];
            bool test = args.Length == 4 && args[1] == "--test";
            string cache = null;
            try
            {
                if (mode == "--icons" && args.Length == 1) { SetIcons(); return 0; }
                if (!Modes.Contains(mode) || (args.Length > 1 && !test)) throw new ArgumentException("Choose a game shortcut.");
                cache = test ? BetaAssets.CheckedPath(Root, ".test") : BetaAssets.CheckedPath(
                    Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Race-n-Chase/Open Beta");
                Directory.CreateDirectory(cache);
                Plain(cache);
                BetaAssets.CheckedPath(cache, "session.lock");
                using (SetupGuard.OpenSession(cache))
                {
                    XElement map;
                    using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("layout.gz"))
                    using (var inflater = new GZipStream(stream, CompressionMode.Decompress))
                        map = XElement.Load(inflater);
                    if (Hash(BetaAssets.CheckedPath(Root, "modloader/.data/Flac.dll")) != (string)map.Attribute("decoder"))
                        throw new InvalidDataException("The audio decoder does not match this build.");
                    SetupGuard.CheckEngine(BetaAssets.CheckedPath(Root, "modloader/.data/engine/gta3.exe"),
                                           (string)map.Attribute("player"), Hash);
                    if (!test) SetIcons();
                    string profiles = BetaAssets.CheckedPath(cache, "profiles");
                    Directory.CreateDirectory(profiles);
                    string original = Original(cache, test ? args[2] : null);
                    if (original == null) return 0;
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
                    string cli = "-modprof \"" + profile + "\"";
                    if (test && args[3] == "prepare") cli += " --prepare-only";
                    else if (test && args[3] == "verify" && mode != "--stock") cli += " --verify-beta";
                    string engine = BetaAssets.CheckedPath(cache, "runtime/re3/gta3.exe");
                    SetupGuard.CheckEngine(engine, (string)map.Attribute("player"), Hash);
                    var start = new ProcessStartInfo(engine, cli);
                    start.WorkingDirectory = cache;
                    start.UseShellExecute = false;
                    if (test) start.WindowStyle = ProcessWindowStyle.Hidden;
                    using (var player = Process.Start(start))
                    {
                        player.WaitForExit();
                        return player.ExitCode;
                    }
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
    }
}
