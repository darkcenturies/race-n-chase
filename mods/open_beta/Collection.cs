using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using System.Xml.Linq;

namespace GtaCollection
{
    sealed class Edition
    {
        internal readonly string Name;
        internal readonly string Engine;
        internal readonly string DefaultMod;

        internal Edition(string name, string engine, string defaultMod)
        {
            Name = name;
            Engine = engine;
            DefaultMod = defaultMod;
        }


        internal bool IsBetaStory { get { return Name == "GTA III Beta Story"; } }
        internal string ContentPreset { get { return IsBetaStory ? "GTA III Beta" : Name; } }
        internal bool IsClean { get { return DefaultMod == null; } }
        public override string ToString() { return Name; }
    }

    sealed class Mod
    {
        internal int Priority = ModPriorities.Default;
        internal string Id;
        internal string Name;
        internal string PackId, PackName;
        internal string Scope;
        internal string GameVariant;
        internal string[] Dependencies;
        internal string AssetRoot;
        internal string NativeFeature;
        internal string NativeFolder;
        internal bool LooseNative;
        internal string ComponentOf, Needs, MountAs;
        internal bool DefaultEnabled;
        internal bool ReplacesModernCatalina;
        internal string DefaultIn;
        // Live selections can activate a mod that was disabled at launch.
        // Load its recipe on first use, including empty native-only mods.
        List<ArchiveReuse> reusedArchives;
        internal List<ArchiveReuse> ReusedArchives
        {
            get
            {
                if (reusedArchives == null)
                    reusedArchives = DropInAssets == null
                        ? ArchiveReuse.Read(AssetRoot).ToList() : new List<ArchiveReuse>();
                return reusedArchives;
            }
        }
        internal Dictionary<string, string> DropInAssets;
        internal bool AutoEnableDropIn, RootFolder;
        internal Mod Preview() { return (Mod)MemberwiseClone(); }
        internal XElement[] Previous = new XElement[0];

        internal Mod WithoutPlacements()
        {
            var copy = (Mod)MemberwiseClone();
            copy.DropInAssets = DropInAssets.Where(p => !p.Key.EndsWith(".ipl", StringComparison.OrdinalIgnoreCase))
                .ToDictionary(p => p.Key, p => p.Value, DropInAssets.Comparer);
            return copy;
        }

        public override string ToString() { return Name; }
    }

    // Development assemblies use editable files. A packaged library must never
    // pick up an older catalog or a different game's receipts from disk.
    static class ReleaseData
    {
        internal static XElement Read(string root, string name)
        {
#if COLLECTION_PACKAGED
            using (var stream = typeof(ReleaseData).Assembly.GetManifestResourceStream(name))
            {
                if (stream != null) return XElement.Load(stream);
                if (name == "gta2000-world-parts.xml") return null;
                throw new InvalidDataException("Missing collection resource: " + name);
            }
#else
            string path = Path.Combine(root, "runtime", name);
            return File.Exists(path) ? XElement.Load(path) : null;
#endif
        }

        internal static bool HasWorldParts(string root)
        {
#if COLLECTION_PACKAGED
            return typeof(ReleaseData).Assembly.GetManifestResourceInfo("gta2000-world-parts.xml") != null;
#else
            return File.Exists(Path.Combine(root, "runtime", "gta2000-world-parts.xml"));
#endif
        }
    }

    public static partial class Collection
    {
        internal static string E3Paint { get { return ResourceBindings.Paint; } }
        internal static class ResourceBindings
        {
            static readonly string[][] Rows = ModTable("resources").ToArray();
            static bool Token(string value)
            {
                return value.Length > 0 && value.All(c => c == '-' || c == '_' || (c >= '0' && c <= '9') ||
                    (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'));
            }
            static readonly string[] Atlas = Rows.FirstOrDefault(r => r.Length == 3 && r[0] == "menu-provider" &&
                Token(r[1]) && Token(r[2])) ?? new[] { "", "", "" };
            internal static readonly string Menu = Atlas[1], MenuRow = Atlas[2];
            internal static readonly string Paint = Rows.Where(r => r.Length == 2 && r[0] == "paint-provider" &&
                Token(r[1])).Select(r => r[1]).FirstOrDefault() ?? "";
            static readonly string[][] Operations = ModTable("groups")
                .Where(r => r.Length == 3 && r[0] == "operation" && ValidId(r[2])).ToArray();
            internal static string Owner(string operation)
            {
                return Operations.Where(r => r[1] == operation).Select(r => r[2]).FirstOrDefault() ?? "";
            }
            internal static string Operation(string id)
            {
                return Operations.Where(r => r[2] == id).Select(r => r[1]).FirstOrDefault();
            }
            internal static bool InterfacePart(Mod mod)
            {
                var role = Operation(mod.Id);
                return role == "pager" || role == "icons" || role == "portraits";
            }
            internal static readonly ILookup<string, string> Hints = Rows.Where(r => r.Length == 3 && r[0] == "hint")
                .ToLookup(r => r[1], r => r[2]);
            internal static readonly ILookup<string, string> Readers = Rows.Where(r => r.Length == 3 && r[0] == "reader")
                .ToLookup(r => r[1], r => r[2]);
            internal static readonly HashSet<string> Simple = new HashSet<string>(
                Rows.Where(r => r.Length == 2 && r[0] == "simple").Select(r => r[1]));
        }
        internal static string BetaMenuColours { get { return ResourceBindings.Menu; } }
        // Stable profile order and owner IDs are part of saved profiles and
        // native manifest validation. First-run choices live in launcher.tsv.
        internal static readonly Edition[] Editions = {
            new Edition("GTA Forever", "reVC", "forever-campaign"),
            new Edition("GTA 2000", "re3", "masks-campaign"),
            new Edition("GTA III Alpha", "re3", "iii-alpha-demo"),
            new Edition("GTA III Beta", "re3", "iii-beta-demo"),
            new Edition("GTA Vice City Beta", "reVC", "vc-beta-demo"),
            new Edition("GTA III Beta Story", "re3", "e3-player"),
        };
        internal static readonly Edition[] CleanEditions = {
            new Edition("Clean re3", "re3", null),
            new Edition("Clean reVC", "reVC", null),
        };
#if RNC_STANDALONE
        internal static readonly string Root = FirstLaunch.Cache(Environment.GetCommandLineArgs().Skip(1).ToArray());
#elif PORTABLE_BETA || INTEGRATED_BETA
        internal static readonly string Root = Path.GetFullPath(Path.Combine(
            Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), @"..\.."));
#else
        internal static readonly string Root = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location);
#endif
        static readonly string[] GameFolders = { "anim", "audio", "data", "flight-cabin", "models", "movies", "skins", "text", "txd" };
        static readonly Regex Token = new Regex("^[a-z0-9][a-z0-9-]{0,62}$");
        const string LooseModPrefix = "loose-vehicle-";
        const string SeenDropIn = "# drop-in ";
        internal static bool ValidId(string id) { return Token.IsMatch(id); }
        static readonly StringComparer Paths = StringComparer.OrdinalIgnoreCase;
        const string ViceCityFontHash = "789DE34EB6982E7F38E452DBF7758F2BF88AA3D0799719EC7AD13090E19469A4";
        const string FontFile = @"models\fonts.txd";
        const string SteamFontChunk = "12110_12111_53c33cef86524bf145bef79a90f440e47c366dfb.chunk";
        static readonly string[] CoreFiles = { @"data\main.scm", @"models\gta3.dir", @"models\gta3.img" };
        static readonly string[,] KnownBase = {
            { "re3", "E4F809E770418842565C86D133EDF88F42C85D61A4825D1322CD70C584D17E96", "773B90354A7CCE1AF62B490FE778254F10B2B4B7A743A42909ED51862D54D987", "D0195989D780A021698523DA296822D59CBB8B3EA45C639C3E8F5334DE6EEC25" },
            { "reVC", "878E4B5DDA0952AF06A9A04DC6C9AC6B8F3166EED9A89966550E8B51E065254D", "30C286D2D468C607F3B11D367AD51A7D7FBE2025913432C1EB8FA619BF1ECAE6", "FE465B1444465BABDCA490AA8402DA0B735B2018629D3F4FDF3692391E22E995" },
        };

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        static extern bool CreateHardLink(string link, string existingFile, IntPtr reserved);

        [DllImport("user32.dll")]
        static extern short GetAsyncKeyState(int key);

        // Called by the pinned-source Windows game host before it opens a window.
        public static int LaunchPreset(string engine)
        {
            string[] args = Environment.GetCommandLineArgs().Skip(1).ToArray();
            int result = 1;
#if PORTABLE_BETA
            if (args.Length == 0) args = new[] { "-modprof", "GTA III Beta Story" };
#endif
#if RNC_STANDALONE
            System.Threading.Tasks.Task<List<Mod>> discovery = null;
            var thread = new Thread(() => result = FirstLaunch.Run(args, profile => Run(profile, engine, discovery),
                DirectBeta.StartupWindow, profile => {
                    var launch = Editions.Concat(CleanEditions).Single(item => Paths.Equals(item.Name, profile[1]));
                    var content = ContentEdition(launch);
                    return discovery = System.Threading.Tasks.Task.Run(() => Discover(content));
                }));
#else
            var thread = new Thread(() => result = Run(args, engine));
#endif
            thread.SetApartmentState(ApartmentState.STA);
            thread.Start();
#if RNC_STANDALONE
            // The profile STA validates the package while the host thread
            // compiles the largest first-launch methods. Preparing a method
            // does not execute it or access the profile currently being staged.
            if (Environment.ProcessorCount > 1)
            {
                const BindingFlags flags = BindingFlags.Static | BindingFlags.Instance | BindingFlags.NonPublic | BindingFlags.Public;
                foreach (var type in new[] { typeof(Collection), typeof(OriginalPayloads), typeof(BetaMount), typeof(CollectionModProfile),
                                             typeof(BetaAssets), typeof(FirstLaunch), typeof(DirectBeta), typeof(PixelGfx) })
                foreach (var method in type.GetMethods(flags | BindingFlags.DeclaredOnly))
                    switch (method.Name)
                    {
                        case "Run": case "Discover": case "ReadProfile": case "Resolve": case "StartGame":
                        case "AddTree": case "PrepareSelection": case "BuildImage": case "Restore":
                        case "Open": case "StampFiles": case "PrepareCatalog": case "EnterGame":
                        case "PrepareProfile": case "Build": case "BuildFiles": case "TrackMounts": case "StageModule":
                        case "StageClassicSwitches": case "StageClassicPlugins": case "StageInPlaceLoader":
                        case "StageCleanFeatures": case "ResolveFiles": case "ModInputs": case "Tree":
                            if (method.ContainsGenericParameters) continue;
                            System.Runtime.CompilerServices.RuntimeHelpers.PrepareMethod(method.MethodHandle);
                            break;
                    }
            }
#endif
            thread.Join();
            return result;
        }

        // Both shortcuts must use the exact same discovery, menu, priorities,
        // saved selections and native features. Only the mission and save
        // directory depend on the original shortcut.
        internal static Edition ContentEdition(Edition launch)
        {
#if INTEGRATED_BETA
            if (launch.Name == "GTA III Beta" && PortableBeta.Active(launch))
                return Editions.Single(e => e.IsBetaStory);
#endif
            return launch;
        }

        static int Run(string[] args, string engineName, System.Threading.Tasks.Task<List<Mod>> discovery = null)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Edition edition = null;
            bool reportToProfile = true;
            bool unattended = args.Contains("--base-game") || args.Contains("--prepare-only");
#if INTEGRATED_BETA
#if RNC_PLAYER
            DirectBeta.Verify = false;
#else
            DirectBeta.Verify = args.Contains("--verify-beta");
#endif
            unattended |= DirectBeta.Verify;
#endif
            try
            {
                if (args.Length >= 2 && args[0] == "-modprof")
                    edition = Editions.Concat(CleanEditions).SingleOrDefault(item => Paths.Equals(item.Name, args[1]));
                if (edition == null)
                    throw new InvalidOperationException("Open a collection game shortcut.");
                if (engineName != null && !Paths.Equals(edition.Engine, engineName))
                    throw new ArgumentException(edition.Name + " requires " + edition.Engine + ".exe.");
#if PORTABLE_BETA
                if (edition.ContentPreset != "GTA III Beta") throw new ArgumentException("Choose Demo or Story.");
                PortableBeta.Prepare(edition);
#endif
                Edition launch = edition;
                edition = ContentEdition(launch);
                if (args.Length == 3 && args[2] == "--priorities")
                {
#if PORTABLE_BETA
                    if (!EnsureOriginal(edition, "re3", null, null, false)) return 1;
                    BetaAssets.Build(Root, BasePath("re3"));
#endif
                    using (var editor = ModPriorities.Editor(edition)) editor.ShowDialog();
                    return 0;
                }
                string source = null;
                string fontSource = null;
                string spawnCar = null;
                bool vulkan = false;
                bool prepareOnly = false;
                bool configure = false;
                bool stock = false;
                for (int i = 2; i < args.Length; i++)
                {
#if RNC_STANDALONE
                    if (args[i] == "--prepare-only" && edition.IsClean && !prepareOnly)
                    {
                        prepareOnly = true;
                        continue;
                    }
#endif
                    if (args[i] == "--base-game" && source == null && i + 1 < args.Length)
                        source = args[++i];
                    else if (args[i] == "--vc-fonts" && edition.Engine == "reVC" && fontSource == null && i + 1 < args.Length)
                        fontSource = args[++i];
                    else if (args[i] == "-spawncar" && edition.Engine == "re3" && spawnCar == null)
                    {
                        if (++i == args.Length || !Regex.IsMatch(args[i], @"\A[A-Za-z0-9_]{1,23}\z"))
                            throw new ArgumentException("-spawncar needs a vehicle model name, for example police.");
                        spawnCar = args[i];
                    }
                    else if (args[i] == "--vulkan" && edition.Name == "GTA 2000" && !vulkan)
                        vulkan = true;
                    else if (args[i] == "--prepare-only" && edition.ContentPreset == "GTA III Beta" && !prepareOnly)
                        prepareOnly = true;
#if INTEGRATED_BETA
                    else if (args[i] == "--verify-beta" && (edition.ContentPreset == "GTA III Beta" || edition.IsClean))
                        continue;
#endif
                    else if (args[i] == "--configure" && !configure)
                        configure = true;
                    else if (args[i] == "--stock" && !stock)
                        stock = true;
                    else
                        throw new ArgumentException("Unsupported launch argument: " + args[i]);
                }
#if INTEGRATED_BETA
                if (DirectBeta.Verify && (stock || configure || prepareOnly || spawnCar != null || source != null))
                    throw new ArgumentException("Verify a normal Beta profile with its saved game directory.");
#endif
                if (stock && (configure || vulkan))
                    throw new ArgumentException("Stock mode uses the pinned native DX9 engine.");
                configure = !stock && (configure || (!unattended && GetAsyncKeyState(0x10) < 0));
                var reviewed = stock ? null : Reviewed(edition);
                // Failed first use must not create last-launch-error.txt in a new
                // profile and make a subsequent clean retry look like prior data.
                reportToProfile = reviewed == null;
#if PORTABLE_BETA
                if (!EnsureOriginal(edition, "re3", source, null, unattended)) return 1;
                BetaAssets.Build(Root, BasePath("re3"));
#endif
#if !PORTABLE_BETA
                // Verify the selected game in parallel with discovering the mod
                // library. Keep the picker and explicit imports on this thread.
                var original = (edition.ContentPreset == "GTA III Beta" || (edition.IsClean && edition.Engine == "re3")) && source == null
                    ? BetaOriginal.CheckSaved() : null;
#endif
                var mods = stock ? new List<Mod>() :
                    discovery == null ? Discover(edition) : discovery.GetAwaiter().GetResult();
                List<Mod> enabled;
                var selected = PrepareSelection(edition, mods, configure, stock, reviewed, Root, out enabled);
                var originals = OriginalPayloads.Read(Root);
                var engines = new[] { edition.Engine }.Concat(enabled.SelectMany(mod => mod.ReusedArchives)
                    .SelectMany(archive => archive.RequiredEngines)).Concat(enabled.SelectMany(mod => OriginalPayloads.For(originals, mod))
                    .SelectMany(OriginalPayloads.Engines)).Distinct();
                foreach (string engine in engines)
                {
                    if (unattended && engine != edition.Engine && !Directory.Exists(BasePath(engine)))
                        throw new InvalidOperationException(edition.Name + " also needs the original " + OriginalName(engine) + " data.");
#if !PORTABLE_BETA
                    if (engine == "re3" && original != null)
                    {
                        BetaOriginal.UseChecked(original);
                        continue;
                    }
#endif
                    if (!EnsureOriginal(edition, engine, engine == edition.Engine ? source : null, fontSource, unattended)) return 1;
                }
                var required = mods.Where(m => m.Scope == "shared" || m.Scope == edition.Name || enabled.Contains(m) || edition.IsClean);
                Action<Mod> restore = mod =>
                {
                    bool changed = false;
                    foreach (var file in OriginalPayloads.For(originals, mod))
                        if (file.Attribute("worldImage") == null && OriginalPayloads.Engines(file).All(e => Directory.Exists(BasePath(e))))
                            changed |= OriginalPayloads.Restore(Root, Path.GetDirectoryName(mod.AssetRoot), file, BasePath);
                    if (changed && mod.DropInAssets != null)
                    {
                        // Match a fresh enumeration, including the position of
                        // files just restored from the player's original game.
                        mod.DropInAssets.Clear();
                        ReadReplacements(mod.DropInAssets, mod.AssetRoot, edition);
                    }
                };
#if RNC_STANDALONE
                // A folder's archives may depend on its loose files. Keep those
                // restores in manifest order, with unrelated folders independent.
                try
                {
                    var options = new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = 4 };
                    System.Threading.Tasks.Parallel.ForEach(required.GroupBy(m => m.AssetRoot, Paths), options,
                        group => { foreach (Mod mod in group) restore(mod); });
                }
                catch (AggregateException error) { throw error.GetBaseException(); }
#else
                foreach (Mod mod in required) restore(mod);
#endif
                if (selected.ReviewedStart != null && !configure)
                    InitializeReviewed(edition, selected.ReviewedStart);
                reportToProfile = true;
                return StartGame(edition, mods, enabled, selected, vulkan, configure, stock, spawnCar, prepareOnly, launch != edition && !stock && !configure);
            }
            catch (Exception error)
            {
                if (edition != null && reportToProfile) RecordLaunchError(edition, error.Message);
                if (unattended) Console.Error.WriteLine(error.Message);
#if PORTABLE_BETA
                else MessageBox.Show(error.Message, "GTA III Beta", MessageBoxButtons.OK, MessageBoxIcon.Error);
#elif RNC_STANDALONE
                else MessageBox.Show(error.Message, "Race'n'Chase", MessageBoxButtons.OK, MessageBoxIcon.Error);
#else
                else MessageBox.Show(error.Message, "GTA Forever Collection", MessageBoxButtons.OK, MessageBoxIcon.Error);
#endif
                return 1;
            }
        }

        static bool EnsureOriginal(Edition edition, string engine, string source, string fontSource, bool unattended)
        {
            string destination = BasePath(engine);
#if !PORTABLE_BETA
            if (engine == "re3" && (edition.IsClean || edition.ContentPreset == "GTA III Beta") && BetaOriginal.UsePath(source, destination))
                return BetaOriginal.SelectOriginal(source, unattended);
#endif
            string key;
            using (var hash = SHA256.Create())
                key = Convert.ToBase64String(hash.ComputeHash(System.Text.Encoding.UTF8.GetBytes(destination.ToUpperInvariant())));
            using (var mutex = new Mutex(false, "GtaCollectionBase-" + key.Replace('/', '_')))
            {
                try { mutex.WaitOne(); }
                catch (AbandonedMutexException) { }
                try
                {
                    if (Directory.Exists(destination))
                    {
                        if (engine != "reVC") return true;
                        string target = Path.Combine(destination, FontFile);
                        if (MatchesViceCityFont(target)) return true;
                        string original = SelectViceCityFont(source, fontSource, unattended);
                        if (original == null) return false;
                        Directory.CreateDirectory(Path.GetDirectoryName(target));
                        string temporary = target + ".import-" + Guid.NewGuid().ToString("N");
                        try
                        {
                            CopyViceCityFont(original, temporary);
                            if (File.Exists(target)) File.Replace(temporary, target, null);
                            else File.Move(temporary, target);
                        }
                        finally { File.Delete(temporary); }
                        return true;
                    }
                    if (source == null)
                    {
                        using (var folder = new FolderBrowserDialog())
                        {
                            folder.Description = "Select your classic PC " + OriginalName(engine) +
                                " folder so " + edition.Name + " can use its original game files.";
                            folder.ShowNewFolderButton = false;
                            if (folder.ShowDialog() != DialogResult.OK) return false;
                            source = folder.SelectedPath;
                        }
                    }
                    return InstallOriginal(engine, source, fontSource, unattended);
                }
                finally { mutex.ReleaseMutex(); }
            }
        }

        static string Hash(string path)
        {
            using (var file = File.OpenRead(path))
#if RNC_STANDALONE
            using (var hash = new SHA256Cng())
#else
            using (var hash = SHA256.Create())
#endif
                return BitConverter.ToString(hash.ComputeHash(file)).Replace("-", "");
        }

        static string BasePath(string engine)
        {
#if !PORTABLE_BETA
            if (engine == "re3" && BetaOriginal.Original != null) return BetaOriginal.Original;
#endif
#if PORTABLE_BETA
            return Path.Combine(PortableBeta.User, "shared", "GTA III");
#else
            return Path.Combine(Root, "shared", engine == "re3" ? "GTA III" : "Vice City");
#endif
        }

        static string OriginalName(string engine)
        {
            return engine == "re3" ? "GTA III" : "GTA Vice City";
        }

        static bool MatchesViceCityFont(string path)
        {
            return File.Exists(path) && Hash(path) == ViceCityFontHash;
        }

        static string SelectViceCityFont(string source, string supplied, bool unattended)
        {
            if (supplied != null)
            {
                if (MatchesViceCityFont(supplied)) return supplied;
                throw new InvalidDataException("The selected Vice City font file does not match the supported English PC original: " + supplied);
            }
            if (source != null)
            {
                var game = new DirectoryInfo(source);
                string candidate = Path.Combine(game.FullName, FontFile);
                if (MatchesViceCityFont(candidate)) return candidate;
                var common = game.Parent;
                if (common != null && Paths.Equals(common.Name, "common") && common.Parent != null && Paths.Equals(common.Parent.Name, "steamapps"))
                {
                    candidate = Path.Combine(common.Parent.FullName, "content", SteamFontChunk);
                    if (MatchesViceCityFont(candidate)) return candidate;
                }
            }
            // Steam writes single-file downloads to its primary library on some installations.
            string steamRoot = Microsoft.Win32.Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath", null) as string;
            if (!String.IsNullOrEmpty(steamRoot))
            {
                string cached = Path.Combine(steamRoot, "steamapps", "content", SteamFontChunk);
                if (MatchesViceCityFont(cached)) return cached;
            }
            const string reason = @"Vice City's models\fonts.txd is missing or differs from the supported English PC original.";
            if (unattended) throw new InvalidDataException(reason + " Supply the original with --vc-fonts <file>.");
            using (var picker = new OpenFileDialog())
            {
                picker.Title = reason + " Select the original font file.";
                picker.Filter = "Vice City font files|fonts.txd;*.chunk|All files|*.*";
                if (picker.ShowDialog() != DialogResult.OK) return null;
                if (MatchesViceCityFont(picker.FileName)) return picker.FileName;
                throw new InvalidDataException("The chosen file does not match the original English Vice City fonts. See Read Me.txt for Steam recovery.");
            }
        }

        static void CopyViceCityFont(string source, string target)
        {
            File.Copy(source, target);
            if (!MatchesViceCityFont(target)) throw new InvalidDataException("Vice City models\\fonts.txd changed during import. Retry with the original file.");
        }

        internal static void ValidateOriginal(string engine, string source)
        {
            if (Under(source, Root) || Under(Root, source))
                throw new InvalidOperationException("Select the original game outside the collection folder.");
            int row = engine == "re3" ? 0 : 1;
            for (int i = 0; i < CoreFiles.Length; ++i)
            {
                string core = Path.Combine(source, CoreFiles[i]);
                if (!File.Exists(core) || Hash(core) != KnownBase[row, i + 1])
                    throw new InvalidDataException("The supported classic PC " + OriginalName(engine) + ": " + CoreFiles[i] +
                        (File.Exists(core) ? " differs from the supported classic PC version." : " is missing.") +
                        " Select the original game folder containing data and models.");
            }
        }

        static bool InstallOriginal(string engine, string source, string fontSource, bool unattended)
        {
            source = Path.GetFullPath(source);
            string destination = BasePath(engine);
            ValidateOriginal(engine, source);
            string font = engine == "reVC" ? SelectViceCityFont(source, fontSource, unattended) : null;
            if (engine == "reVC" && font == null) return false;

            var files = new Dictionary<string, string>(Paths);
            foreach (string folder in GameFolders)
                AddTree(files, source, Path.Combine(source, folder), BaseFile);
            if (font != null) files[FontFile] = font;
            string temporary = destination + ".import-" + Guid.NewGuid().ToString("N");
            Directory.CreateDirectory(temporary);
            try
            {
                foreach (var file in files)
                {
                    string target = Path.Combine(temporary, file.Key);
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    if (font != null && Paths.Equals(file.Key, FontFile)) CopyViceCityFont(file.Value, target);
                    else File.Copy(file.Value, target);
                }
#if PORTABLE_BETA
                if (engine == "re3") BetaAssets.ValidateImport(temporary);
#endif
                Directory.Move(temporary, destination);
                return true;
            }
            finally
            {
                if (Directory.Exists(temporary)) Directory.Delete(temporary, true);
            }
        }

        static bool Under(string path, string root)
        {
            return Paths.Equals(path.TrimEnd('\\'), root.TrimEnd('\\')) ||
                path.StartsWith(root.TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase);
        }

        static bool BaseFile(string relative)
        {
            string name = Path.GetFileName(relative);
            return !new[] { "txd.img", "txd.dir", "sound.cache", "desktop.ini" }.Contains(name, Paths);
        }

        static bool AssetFile(string relative)
        {
            string directory = relative.Split(Path.DirectorySeparatorChar)[0];
            string extension = Path.GetExtension(relative);
            return GameFolders.Contains(directory, Paths) && BaseFile(relative) &&
                !new[] { ".exe", ".dll", ".asi", ".val", ".bat", ".cmd", ".ps1", ".lnk" }.Contains(extension, Paths);
        }

        static bool NativeRootAsset(string relative)
        {
            string root = relative.Split(Path.DirectorySeparatorChar)[0];
            string extension = Path.GetExtension(relative);
            return AssetFile(relative) || relative == "gamecontrollerdb.txt" ||
                (new[] { "textures", "neo" }.Contains(root, Paths) &&
                 new[] { ".dat", ".txd", ".png", ".bmp", ".tga" }.Contains(extension, Paths));
        }

        static bool NativeModAsset(string relative)
        {
            return BaseFile(relative) &&
                !new[] { ".exe", ".dll", ".asi", ".bat", ".cmd", ".ps1", ".lnk" }.Contains(Path.GetExtension(relative), Paths);
        }

        // Collection folders expose standard file names. Older native modules
        // still read the original runtime paths in the temporary launch view.
        static string NativeAssetKey(string family, string relative)
        {
            if (family == "valkyrie-gta2-effects" && Paths.Equals(relative, "fireballs.txd"))
                return "fireballs.rwtexture";
            if (family == "valkyrie-opening-masks" || family == "valkyrie-buskers" ||
                family == "romaniandavid-alpha-assets")
            {
                string extension = Path.GetExtension(relative);
                if (Paths.Equals(extension, ".dff")) return Path.ChangeExtension(relative, ".rwmodel");
                if (Paths.Equals(extension, ".txd")) return Path.ChangeExtension(relative, ".rwtexture");
            }
            return relative;
        }

        static string NativeAssetPath(string family, string relative)
        {
            return Path.Combine("modloader", family, NativeAssetKey(family, relative));
        }

        static void AddTree(IDictionary<string, string> files, string root, string directory, Func<string, bool> include)
        {
            if (!Directory.Exists(directory)) return;
            if ((File.GetAttributes(directory) & FileAttributes.ReparsePoint) != 0)
                throw new InvalidDataException("A linked directory is outside the collection asset contract: " + directory);
            var dir = new DirectoryInfo(directory);
            var children = new List<string>();
            foreach (var file in dir.EnumerateFileSystemInfos())
            {
                string path = file.FullName;
                if (file is DirectoryInfo) { children.Add(path); continue; }
                if ((file.Attributes & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("A linked file is outside the collection asset contract: " + path);
                string relative = path.Substring(root.TrimEnd('\\').Length + 1);
                if (include(relative)) files[relative] = path;
            }
            foreach (string child in children)
                AddTree(files, root, child, include);
        }

        static readonly string[] TableNames = { "world", "vehicles", "missions", "interface", "room", "radio", "rewards", "glass", "features", "resources", "groups", "weapons", "scripts", "outfits" };

        static string TablePath(string name)
        {
            if (name == "launcher" || Array.IndexOf(TableNames, name) >= 0)
            {
                string relative = "engine/profiles/" + name + ".tsv";
#if RNC_STANDALONE
                string path = BetaAssets.CheckedPath(AppDomain.CurrentDomain.BaseDirectory, relative);
#else
                string path = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, relative);
#endif
                if (File.Exists(path) && new FileInfo(path).Length <= 2097152) return path;
            }
            return "";
        }

        internal static IEnumerable<string[]> ModTable(string name)
        {
            string path = TablePath(name);
            if (path.Length == 0) yield break;
            string text = File.ReadAllText(path);
            if (text.IndexOf('\0') >= 0) yield break;
            using (var input = new StringReader(text))
            {
                string line;
                while ((line = input.ReadLine()) != null)
                    if (line.Length != 0 && line[0] != '#') yield return line.Split('\t');
            }
        }

        static HashSet<string> EnabledTables(Edition edition, bool stock, bool configure)
        {
            var enabledTables = new HashSet<string>(StringComparer.Ordinal);
            if (!stock && !configure)
                foreach (var row in ModTable("resources"))
                    if (row.Length == 3 && row[0] == "table" &&
                        (row[2] == "*" || (row[2] == "@clean" && edition.IsClean) || row[2] == edition.ContentPreset))
                        enabledTables.Add(row[1]);
            return enabledTables;
        }

        internal static void SetStoryEnvironment(ProcessStartInfo start, Edition edition, bool stock, bool configure)
        {
            bool story = edition.IsBetaStory && !stock && !configure;
            start.EnvironmentVariables["GTA_COLLECTION_BETA_STORY"] = story ? "1" : "0";
            // DirectBeta copies values into the current process. Explicitly clear any
            // inherited route even when switching to an unrelated profile.
            string rules = "";
            string team = "";
            string groups = "";
            var enabledTables = EnabledTables(edition, stock, configure);
            // Only known readers receive paths. Never forward a user-supplied path.
            foreach (string name in TableNames)
                start.EnvironmentVariables["GTA_COLLECTION_TABLE_" + name] =
                    enabledTables.Contains(name) ? TablePath(name) : "";
#if RNC_STANDALONE
            if (!stock && !configure && edition.ContentPreset == "GTA III Beta")
            {
                string menu = BetaAssets.CheckedPath(AppDomain.CurrentDomain.BaseDirectory,
                    "engine/profiles/open-beta-menu.tsv");
                if (File.Exists(menu)) groups = menu;
            }
            if (story)
            {
                // Supply the table even when City & Roads starts disabled. The live
                // component list decides which positions apply to outstanding pickups.
                string path = BetaAssets.CheckedPath(AppDomain.CurrentDomain.BaseDirectory,
                    "modloader/City & Roads/locations.dat");
                if (File.Exists(path)) rules = path;
                string roll = BetaAssets.CheckedPath(AppDomain.CurrentDomain.BaseDirectory,
                    "modloader/Beta Credits/team.txt");
                if (File.Exists(roll)) team = roll;
            }
#endif
            start.EnvironmentVariables["GTA_COLLECTION_LOCATIONS"] = rules;
            start.EnvironmentVariables["GTA_COLLECTION_CREDITS_TEAM"] = team;
            start.EnvironmentVariables["GTA_COLLECTION_MOD_GROUPS"] = groups;
        }

        // Defer reading until after Collection initializes its root and path checks.
        // Rules can select discovered providers, never add executable paths or
        // grant native feature permissions.
        internal static class Launcher
        {
            static readonly string[][] Rows = ModTable("launcher").ToArray();
            static readonly string[][] Rules = Rows.Where(r => r.Length == 3 && ValidId(r[2])).ToArray();

            // A cross-profile model can be opted in only as a complete, passive
            // loose set. Never let a rule introduce code or mount a whole pack.
            internal sealed class ModelSet
            {
                internal string Scope, Id, Required;
                internal string[] Files;

                internal bool Matches(Mod mod)
                {
                    return mod.Scope == Scope && mod.Id == Id && mod.PackId == null && mod.DefaultEnabled &&
                        String.IsNullOrEmpty(mod.Needs) && String.IsNullOrEmpty(mod.ComponentOf) &&
                        String.IsNullOrEmpty(mod.NativeFeature) && String.IsNullOrEmpty(mod.GameVariant) &&
                        mod.Dependencies.Length == 0 && mod.DropInAssets != null &&
                        mod.DropInAssets.Count == Files.Length && Files.All(mod.DropInAssets.ContainsKey);
                }
            }

            internal static IEnumerable<ModelSet> Models(Edition edition)
            {
                if (edition.IsClean) yield break;
                foreach (var r in Rows)
                {
                    if (r.Length != 6 || r[0] != "model-set" || r[1] != edition.Name ||
                        !ValidId(r[3]) || !ValidId(r[4])) continue;
                    var files = r[5].Split(' ');
                    if (files.Length > 64 || files.Distinct(Paths).Count() != files.Length ||
                        files.Any(file => !Regex.IsMatch(file, @"\A[A-Za-z0-9_-]{1,63}\.(dff|txd)\z"))) continue;
                    yield return new ModelSet { Scope = r[2], Id = r[3], Required = r[4], Files = files };
                }
            }

            internal static void CompleteGroups(Edition edition, List<Mod> home, LaunchProfile profile)
            {
                if (edition.IsClean) return;
                foreach (var r in Rows.Where(row => row.Length == 4 && row[0] == "pair" &&
                    row[1] == edition.ContentPreset && ValidId(row[2]) && ValidId(row[3])))
                {
                    if (!profile.Mods.Contains(r[2]) && !profile.Mods.Contains(r[3])) continue;
                    foreach (var item in home.Where(m => m.PackId == null && (m.Id == r[2] || m.Id == r[3])))
                        if (profile.Mods.Add(item.Id)) profile.HasNewDropIns = true;
                }
            }

            internal static bool Restricted(Edition edition, string id)
            {
                return Rules.Any(r => (r[0] == "exclusive" || r[0] == "exclusive-default") &&
                    r[2] == id && r[1] != edition.ContentPreset);
            }

            internal static bool Tracks(Edition edition, string id)
            {
                return Rules.Any(r => r[0] == "track" && r[1] == edition.Name && r[2] == id);
            }

            internal static bool Optional(string id)
            {
                return Rules.Any(r => r[0] == "optional" && r[1] == "*" && r[2] == id);
            }

            internal static string Display(Edition edition, string id, string name)
            {
                return Rows.Where(r => r.Length == 4 && r[0] == "label" && r[2] == id &&
                    (r[1] == "*" || r[1] == edition.Name) && r[3].Length > 0 && r[3].Length <= 128 &&
                    !r[3].Any(Char.IsControl)).Select(r => r[3]).FirstOrDefault() ?? name;
            }

            internal static string Primary(Edition edition)
            {
                // Older packages only know the registered campaign owner.
                return Rules.Where(r => r[0] == "primary" && r[1] == edition.Name)
                    .Select(r => r[2]).FirstOrDefault() ?? edition.DefaultMod;
            }

            internal static bool Inherit(Edition edition, string id)
            {
                return Rules.Any(r => r[0] == "inherit" && r[1] == edition.Name && r[2] == id);
            }

            internal static void AddDefaults(Edition edition, List<Mod> home, List<Mod> available,
                                             HashSet<string> defaults)
            {
                foreach (var r in Rules)
                {
                    if (edition.IsClean && r[0] != "local-set" && r[0] != "shared-mod") continue;
                    if (r[0] == "exclusive-default" || r[0] == "local-default")
                    {
                        if (r[1] == edition.ContentPreset)
                            defaults.UnionWith(home.Where(m => m.DefaultEnabled && m.Id == r[2] &&
                                (r[0] != "local-default" || m.Scope == edition.ContentPreset)).Select(m => m.Id));
                        continue;
                    }
                    if (r[1] != "*" && r[1] != edition.Name && r[1] != edition.Engine) continue;
                    if (r[0] == "shared-feature")
                        defaults.UnionWith(available.Where(m => m.Scope == "shared" && m.NativeFeature == r[2]).Select(m => m.Id));
                    else if (r[0] == "feature" || r[0] == "default-feature")
                        defaults.UnionWith(home.Where(m => m.NativeFeature == r[2] &&
                            (r[0] == "feature" || m.DefaultEnabled)).Select(m => m.Id));
                    else if (r[0] == "local-set" && r[2] == "enabled")
                        defaults.UnionWith(home.Where(m => m.Scope == edition.Name && m.DefaultEnabled).Select(m => m.Id));
                    else if (r[0] == "shared-mod")
                        defaults.UnionWith(home.Where(m => m.Scope == "shared" && m.Id == r[2]).Select(m => m.Id));
                    else if (r[0] == "default-mod")
                        defaults.UnionWith(home.Where(m => m.DefaultEnabled && m.Id == r[2]).Select(m => m.Id));
                }
            }

            // The profile can supply switches, never paths or arbitrary INI lines.
            static IEnumerable<string[]> Settings(string section)
            {
                return Rows.Where(r => r.Length == 4 && r[0] == "setting" && r[1] == section &&
                    Regex.IsMatch(r[2], @"\A[A-Za-z0-9_]{1,64}\z") &&
                    !String.Equals(r[2], "DataPath", StringComparison.OrdinalIgnoreCase) &&
                    (r[3] == "0" || r[3] == "1"));
            }

            internal static string SettingLines(string section)
            {
                return String.Concat(Settings(section).Select(r => r[2] + "=" + r[3] + "\r\n"));
            }

            internal static string FeatureDefault(string key)
            {
                return Settings("Features").Where(r => String.Equals(r[2], key, StringComparison.OrdinalIgnoreCase))
                    .Select(r => r[3]).FirstOrDefault();
            }
        }

        // Extended reads features.ini from the child process working directory
        // during startup, before it reads re3.ini. Never replace a mod-owned file.
        internal static void StageCleanFeatures(Edition edition, bool stock, string editionProfile, string scratch)
        {
            if (edition.Engine != "re3" || (!edition.IsClean && !stock)) return;
#if RNC_STANDALONE
            string package = AppDomain.CurrentDomain.BaseDirectory;
            RaceControl.Ensure(package);
            string previous = Path.Combine(editionProfile, "features.ini");
            if (File.Exists(previous))
            {
                foreach (string raw in File.ReadAllLines(previous))
                {
                    string line = raw.Trim();
                    int split = line.IndexOf('=');
                    if (split <= 0 || line.StartsWith("[")) continue;
                    string key = line.Substring(0, split).Trim();
                    string current = RaceControl.Read(package, "Features", key);
                    string fallback = Launcher.FeatureDefault(key) ?? "0";
                    if (String.IsNullOrEmpty(current) || current == fallback)
                        RaceControl.Write(package, "Features", key, line.Substring(split + 1).Trim());
                }
            }
#else
            string target = Path.Combine(scratch, "features.ini");
            if (File.Exists(target)) return;
            string defaults = "[Features]\r\n" + Launcher.SettingLines("Features");
            string settings = Path.Combine(editionProfile, "features.ini");
            if (!File.Exists(settings))
                File.WriteAllText(settings, defaults, new UTF8Encoding(false));
            // mINI keeps the last value of a key. Fill missing options without
            // rewriting a player's partial profile or overriding explicit zeroes.
            string custom = File.ReadAllText(settings);
            string session = custom == defaults ? defaults : defaults + custom;
            File.WriteAllText(target, session, new UTF8Encoding(false));
#endif
        }

        static void StageRuntime(Dictionary<string, string> files, string runtime, string engine)
        {
            string library = Path.Combine(Root, "modloader");
            string legacy = Path.Combine(Root, "runtime", "loader");
            bool unified = File.Exists(Path.Combine(library, "modloader.asi"));
            if (!unified && !Directory.Exists(legacy))
            {
                AddTree(files, runtime, runtime, relative => true);
                return;
            }

            // Ignore engine-local leftovers when updating an older collection.
            AddTree(files, runtime, runtime, relative => !relative.StartsWith(@"modloader\", StringComparison.OrdinalIgnoreCase)
                && !Paths.Equals(relative, "modloader.asi"));
            // Never scan the whole library here. Only selected mods enter the session.
            string loader = unified ? library : legacy;
            if ((File.GetAttributes(loader) & FileAttributes.ReparsePoint) != 0)
                throw new InvalidDataException("Linked Mod Loader directory: " + loader);
            foreach (string name in new[] { "modloader.asi", "modloader.ini" })
            {
                string path = Path.Combine(loader, name);
                if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("Linked Mod Loader file: " + path);
                files[name == "modloader.asi" ? name : Path.Combine("modloader", name)] = path;
            }
            string data = unified ? Path.Combine(library, ".data") : legacy;
            var components = new Dictionary<string, string>(Paths);
            AddTree(components, data, data, name => !Paths.Equals(name, "modloader.asi") &&
                !Paths.Equals(name, "modloader.ini") &&
                (engine == "re3" || !Paths.Equals(name, @"plugins\gta3\re3.modules.dll")));
            foreach (var component in components)
                files[Path.Combine(@"modloader\.data", component.Key)] = component.Value;
        }

        static void ReadReplacements(Dictionary<string, string> assets, string folder, Edition edition)
        {
            AddTree(assets, folder, folder, DropInMods.IsAsset);
            string variant = Path.Combine(Path.GetDirectoryName(folder), "variants", edition.ContentPreset);
            AddTree(assets, variant, variant, DropInMods.IsAsset);
        }

        internal static List<Mod> Discover(Edition edition)
        {
            return Discover(edition, Root);
        }

        // Only discovery reads the supplied content tree. Embedded metadata
        // and profile locations remain bound to the executing assembly.
        internal static List<Mod> Discover(Edition edition, string contentRoot)
        {
            var mods = new List<Mod>();
#if RNC_STANDALONE
            var scans = new List<Action>();
#endif
            var bundled = ReleaseData.Read(Root, "bundled-mods.xml");
            var entries = bundled != null ? bundled.Elements("mod").ToDictionary(
                row => Path.Combine((string)row.Attribute("scope"), (string)row.Attribute("folder")), Paths)
                : new Dictionary<string, XElement>(Paths);
            string shared = Path.Combine(contentRoot, "modloader", "shared");
            var sharedFolders = new HashSet<string>(CollectionModProfile.Folders(shared, bundled)
                .Select(f => Path.GetFileName(f.Key)), Paths);
            var retired = new HashSet<string>(entries.Where(e => (string)e.Value.Attribute("scope") == "shared" &&
                sharedFolders.Contains(Path.GetFileName(e.Key))).SelectMany(e => e.Value.Elements("previous"))
                .Select(p => Path.Combine((string)p.Attribute("preset"), (string)p.Attribute("folder"))), Paths);
            var origins = Editions.Concat(CleanEditions).ToList();
            var scopes = new[] { "shared" }.Concat(origins.Select(item => item.Name));
            foreach (string scope in scopes)
            {
                Edition owner = origins.FirstOrDefault(item => item.Name == scope);
                string directory = Path.Combine(contentRoot, "modloader", scope);
                foreach (var entry in CollectionModProfile.Folders(directory, bundled))
                {
                    string folder = entry.Key;
                    XElement pack = entry.Value;
                    string manifest = Path.Combine(folder, "mod.xml");
                    XElement xml;
                    if (File.Exists(manifest)) xml = XElement.Load(manifest);
                    else if (!entries.TryGetValue(Path.Combine(scope, Path.GetFileName(folder)), out xml))
                    {
                        if (retired.Contains(Path.Combine(scope, Path.GetFileName(folder))) ||
                            (owner != null && owner.Engine != edition.Engine)) continue;
                        Mod loose = DiscoverDropIn(folder, scope);
                        if (loose != null)
                        {
                            if (mods.Any(mod => mod.Id == loose.Id))
                                throw new InvalidDataException("Duplicate mod folder: " + folder);
                            loose.PackId = (string)pack.Attribute("id");
                            loose.PackName = (string)pack.Attribute("name");
                            mods.Add(loose);
                        }
                        continue;
                    }
                    if (xml.Name != "mod" || (string)xml.Attribute("schema") != "1")
                        throw new InvalidDataException("Unrecognized mod manifest: " + manifest);
                    var engines = ((string)xml.Attribute("engines") ?? "").Split(' ');
                    if (!engines.Contains(edition.Engine)) continue;
                    string id = (string)xml.Attribute("id") ?? "";
                    string name = (string)xml.Attribute("name") ?? "";
#if PORTABLE_BETA
                    if (!edition.IsClean && ((id == StoryLoading.Id && !edition.IsBetaStory) ||
                        (id == "e3-loading" && edition.IsBetaStory))) continue;
#endif
                    if (!edition.IsClean && BetaJobs.StoryOnly(id) && !edition.IsBetaStory) continue;
                    if (!edition.IsClean && Launcher.Restricted(edition, id)) continue;
                    name = Launcher.Display(edition, id, name);
                    string category = (string)xml.Attribute("category");
                    if (!String.IsNullOrEmpty(category)) name = category + " / " + name;
                    string variant = (string)xml.Attribute("saveVariant") ?? "";
                    string feature = (string)xml.Attribute("feature") ?? "";
                    string nativeFolder = (string)xml.Attribute("nativeFolder") ?? "";
                    string component = (string)xml.Attribute("componentOf") ?? "";
                    string needs = (string)xml.Attribute("needs") ?? "";
                    // The original pair tied this HUD texture to the booth mission.
                    // Both linked shortcuts now use Story's catalog and save their own missions.
                    if (edition.IsBetaStory && id == "e3-logo" && needs == "iii-beta-demo") needs = "";
                    // Older catalogs tied these stock-slot replacements to the Alpha world archive.
                    if (needs == "iii-alpha-demo" && (id == "alpha-cars" || id == "alpha-pedestrians")) needs = "";
                    string mount = (string)xml.Attribute("mountAs") ?? "";
                    if (new[] { component, needs, mount }.Any(value => value.Length > 0 && !ValidId(value)) ||
                        (mount.Length > 0 && (scope != "GTA 2000" || component.Length == 0)))
                        throw new InvalidDataException("Invalid component in " + manifest);
                    bool looseNative = (string)xml.Attribute("layout") == "loose";
                    // Older bundles opted the two interface replacements in automatically.
                    bool optionalUi = Launcher.Optional(id);
                    bool defaultEnabled = !optionalUi && ((bool?)xml.Attribute("defaultEnabled") ?? false);
                    bool sharedMusicians = scope == "shared" && id == "valkyrie-buskers" && nativeFolder == id;
                    if (nativeFolder.Length != 0 && ((scope != "GTA 2000" && !sharedMusicians) ||
                        !ValidId(nativeFolder) || (!looseNative && !Directory.Exists(Path.Combine(folder, "native"))) ||
                        mods.Any(mod => mod.NativeFolder == nativeFolder)))
                        throw new InvalidDataException("Invalid GTA 2000 native package: " + manifest);
                    var dependencies = xml.Elements("depends").Select(node => (string)node.Attribute("on") ?? "").ToArray();
                    if (!Token.IsMatch(id) || string.IsNullOrWhiteSpace(name) ||
                        (variant.Length != 0 && !Token.IsMatch(variant)) ||
                        dependencies.Any(dep => !Token.IsMatch(dep)) || mods.Any(item => item.Id == id))
                        throw new InvalidDataException("Invalid or duplicate mod metadata: " + manifest);
                    string assets = Path.Combine(folder, "files");
                    if (feature.Length == 0 && nativeFolder.Length == 0 && component.Length == 0 && !Directory.Exists(assets))
                        throw new InvalidDataException("No files folder for " + name);
                    if (id == PixelGfx.ModId && edition.ContentPreset == "GTA III Beta") continue;
                    bool sharedPixel = feature == PixelGfx.ModId && id == feature && scope == "shared";

                    bool sharedAntennas = feature == "rc-vehicle-antennas" && id == feature && scope == "shared";
                    bool betaNative = (id == "beta-dark-glass" || id == "beta-vehicle-lighting" ||
                        id == "beta-gang-sprint" || id == "beta-no-light-streaks" ||
                        id == "beta-manana-horn" || id == "beta-gold-bullion" || id == "beta-yakuza-trim" || id == "beta-bagels" ||
                        id == "beta-space-paint" || id == "beta-lc-plates" || id == "beta-donkey-magazine" ||
                        id == "beta-no-camera-shake" || id == "beta-headlight-flares" ||
                        id == "beta-door-cover" || id == "beta-blast-light" ||
                        id == "beta-impact-blood" || id == "beta-detached-heads" || id == "beta-shot-kick" || id == "beta-player-walk" ||
                        id == "e3-light-glows" || id == "e3-colour-filter" || id == "e3-lit-tiles" ||
                        id == "e3-gray-radar-rim" || id == "e3-ambient-occlusion") &&
                        id == feature && scope == "GTA III Beta" && engines.SequenceEqual(new[] { "re3" });
                    if (feature.Length != 0 && !betaNative && feature != "manual-reload" && !sharedPixel && !sharedAntennas &&
                        !(feature == "fusionfix-re3" && id == feature && scope == "shared" && engines.SequenceEqual(new[] { "re3" })) &&
                        !(feature == "trainer" && id == TrainerId && scope == "shared") &&
                        (owner == null || feature != owner.DefaultMod || id != feature || variant.Length == 0 ||
                         feature == "vc-beta-demo"))
                        throw new InvalidDataException("Unsupported native feature for " + edition.Name + ": " + feature);
                    if (id == PixelGfx.ModId && scope != "shared")
                        throw new InvalidDataException("PixelGFX must be shared: " + manifest);
                    Dictionary<string, string> replacements = null;
                    if ((string)xml.Attribute("layout") == "replacements")
                    {
                        replacements = new Dictionary<string, string>(Paths);
#if RNC_STANDALONE
                        // Keep declaration order and validation serial. Each
                        // scanner owns a separate mod's asset dictionary.
                        scans.Add(() => ReadReplacements(replacements, assets, edition));
#else
                        ReadReplacements(replacements, assets, edition);
#endif
                    }
                    mods.Add(new Mod { DropInAssets = replacements,
                                       PackId = (string)pack.Attribute("id"), PackName = (string)pack.Attribute("name"),
                                       Previous = xml.Elements("previous").ToArray(), DefaultIn = optionalUi ? null : (string)xml.Attribute("defaultIn"),
                                       AutoEnableDropIn = replacements != null && id.StartsWith(LooseModPrefix, StringComparison.Ordinal) &&
                                           (bool?)xml.Attribute("autoEnableDropIn") == true, Id = id, Name = name, Scope = scope, GameVariant = variant, Dependencies = dependencies,
                                       AssetRoot = assets, NativeFeature = feature,
                                       NativeFolder = nativeFolder, LooseNative = looseNative, ComponentOf = component, Needs = needs, MountAs = mount, DefaultEnabled = defaultEnabled,
                                       ReplacesModernCatalina = (bool?)xml.Attribute("replacesModernCatalina") ?? false });
                }
            }
            // User-created folders immediately below modloader are shared by both Betas.
            // Never scan the packaged categories, other games or loader internals as mods.
            string library = Path.Combine(contentRoot, "modloader");
            if ((edition.ContentPreset == "GTA III Beta" || edition.IsClean) && Directory.Exists(library))
            {
                // Standby assets have private loader mounts. Never rediscover
                // those copies (even from a previous launch) as user add-ons.
                var skip = new HashSet<string>(scopes, Paths) { "valkyrie-pixelgfx", "valkyrie-buskers" };
                skip.UnionWith(mods.Select(m => m.NativeFolder).Where(name => !String.IsNullOrEmpty(name)));
                // The launcher records user folders separately from bundled root overlays.
                var additions = Path.Combine(contentRoot, "add-ons.txt");
                var userMods = edition.IsClean && File.Exists(additions)
                    ? new HashSet<string>(File.ReadLines(additions).Select(f => f.Split(Path.DirectorySeparatorChar)[0]), Paths)
                    : null;
                if (bundled != null)
                    foreach (var row in bundled.Elements("library"))
                        skip.Add((string)row.Attribute("section") ?? (string)row.Attribute("folder"));
                foreach (string folder in Directory.EnumerateDirectories(library))
                {
                    string name = Path.GetFileName(folder);
                    if (name.StartsWith(".") || skip.Contains(name) ||
                        (userMods != null && !userMods.Contains(name))) continue;
                    Mod mod = DiscoverDropIn(folder, "root");
                    if (mod == null) continue;
                    mod.Scope = edition.Name;
                    mod.AssetRoot = folder;
                    mod.RootFolder = true;
                    mods.Add(mod);
                }
            }
#if RNC_STANDALONE
            try
            {
                var options = new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = 4 };
                System.Threading.Tasks.Parallel.ForEach(scans, options, scan => scan());
            }
            catch (AggregateException error) { throw error.GetBaseException(); }
            mods.RemoveAll(m => FirstLaunch.MissingPlugins.Contains(m.Id));
#endif
            if (mods.Any(m => m.PackId != null && mods.Any(other => other.Id == m.PackId ||
                (other.PackId == m.PackId && (other.PackName != m.PackName || other.Scope != m.Scope)))))
                throw new InvalidDataException("Duplicate content pack ID.");
            foreach (var group in mods.GroupBy(mod => CollectionModProfile.Label(mod.Name), Paths).Where(g => g.Count() > 1))
                foreach (Mod mod in group)
                    mod.Name += " (" + mod.Scope + ")";
            if (mods.Any(NativeGta2000.IsContent) && mods.GroupBy(mod => CollectionModProfile.Label(mod.Name), Paths).Any(group => group.Count() > 1))
                throw new InvalidDataException("Use unique labels for the GTA 2000 mod list.");
            ModPriorities.Load(edition, mods);
            return mods.OrderBy(item => item.Name, Paths).ToList();
        }

        static Mod DiscoverDropIn(string folder, string scope)
        {
            if ((File.GetAttributes(folder) & FileAttributes.ReparsePoint) != 0) return null;
            // An older installation can retain libraries from other editions.
            // Treat a group of packaged mods as a library, never one loose mod.
            if (scope == "root" && !File.Exists(Path.Combine(folder, "mod.xml")) &&
                Directory.EnumerateDirectories(folder).Any(child =>
                    (File.GetAttributes(child) & FileAttributes.ReparsePoint) == 0 &&
                    File.Exists(Path.Combine(child, "mod.xml")))) return null;
            var assets = new Dictionary<string, string>(Paths);
            AddTree(assets, folder, folder, DropInMods.IsAsset);
            if (assets.Count == 0) return null;
            string name = Path.GetFileName(folder);
            // Keep the IDs already saved by GTA 2000's loose vehicle support.
            string identity = scope == "GTA 2000" ? name : scope + "/" + name;
            string id;
            using (var hash = SHA256.Create())
                id = LooseModPrefix + BitConverter.ToString(hash.ComputeHash(Encoding.UTF8.GetBytes(identity.ToUpperInvariant())),
                    0, 10).Replace("-", "").ToLowerInvariant();
            return new Mod {
                Id = id, Name = name, Scope = scope, GameVariant = "", Dependencies = new string[0],
                NativeFeature = "", NativeFolder = "", DropInAssets = assets, AutoEnableDropIn = true
            };
        }

        static string ProfilePath(Edition edition)
        {
#if PORTABLE_BETA
            return Path.Combine(PortableBeta.Folder(edition.Name), "enabled-mods.txt");
#else
            return Path.Combine(Root, "profiles", edition.Name, "enabled-mods.txt");
#endif
        }

        static void RecordLaunchError(Edition edition, string message)
        {
            try
            {
                string folder = Path.GetDirectoryName(ProfilePath(edition));
                Directory.CreateDirectory(folder);
                File.WriteAllText(Path.Combine(folder, "last-launch-error.txt"),
                    DateTime.UtcNow.ToString("O") + Environment.NewLine + message + Environment.NewLine);
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }

        const string StreetMusiciansMarker = "# street-musicians-v1";
        const string E3LogoMarker = "# e3-logo-v1";
        const string E3WeaponIconsMarker = "# e3-weapon-icons-v1";
        const string TrainerId = "valkyrie-trainer-settings";
        const string TrainerMarker = "# shared-trainer-v1";

        const string SharedSeen = "# shared-mod ";
        static bool SeenShared(string line)
        {
            return line.StartsWith(SharedSeen, StringComparison.Ordinal) && ValidId(line.Substring(SharedSeen.Length));
        }

        // Each previous home had its own default and a record of explicitly disabling it.
        static void SelectShared(Edition edition, List<Mod> mods, LaunchProfile selected, string[] rows)
        {
            foreach (Mod mod in mods.Where(m => m.Previous.Length != 0 || !string.IsNullOrEmpty(m.DefaultIn)))
            {
                if (rows.Contains(SharedSeen + mod.Id)) continue;
                var presets = (mod.DefaultIn ?? "").Split('|');
                bool enabled = presets.Contains(edition.Name) || presets.Contains(edition.ContentPreset);
                foreach (var old in mod.Previous)
                {
                    string id = (string)old.Attribute("id");
                    if (selected.Mods.Remove(id)) enabled = true;
                    if ((string)old.Attribute("preset") != edition.ContentPreset || edition.IsClean) continue;
                    string parent = (string)old.Attribute("parent");
                    string marker = (string)old.Attribute("marker") ?? SeenDropIn + id;
                    if (!rows.Contains(marker) && (parent == null || selected.Mods.Contains(parent)))
                        enabled = true;
                }
                if (enabled) selected.Mods.Add(mod.Id);
                selected.HasNewDropIns = true;
            }
        }

        // Older Demo profiles could select only Donald, and older Story profiles
        // could select just the other actors. Either means Beta Characters is on.
        internal const string BetaCast = "beta-luigi-maria";
        internal const string DonaldLove = "beta-donald-love";

        static void SelectModels(Edition edition, List<Mod> available, LaunchProfile profile, string[] rows)
        {
            // Component-aware profiles may already contain an intentional opt-out.
            foreach (var set in Launcher.Models(edition))
            {
                if (!profile.Mods.Contains(set.Required) ||
                    rows.Any(line => line.Trim() == "# components-v1" || line.Trim() == SharedSeen + set.Id) ||
                    !available.Any(set.Matches)) continue;
                if (available.Any(m => m.Id != set.Id && profile.Mods.Contains(m.Id) && m.DropInAssets != null &&
                    m.DropInAssets.Keys.Any(path => set.Files.Contains(Path.GetFileName(path), Paths)))) continue;
                if (profile.Mods.Add(set.Id)) profile.HasNewDropIns = true;
            }
        }

        // Only the opt-in single-edition export has a reviewed starting selection.
        internal static XElement Reviewed(Edition edition)
        {
            if (edition.ContentPreset != "GTA III Beta") return null;
            var catalog = ReleaseData.Read(Root, "bundled-mods.xml");
            return catalog == null ? null : catalog.Elements("reviewed")
                .SingleOrDefault(e => (string)e.Attribute("profile") == edition.Name);
        }

        static string Digest(Stream input)
        {
            using (var hash = SHA256.Create())
                return BitConverter.ToString(hash.ComputeHash(input)).Replace("-", "").ToLowerInvariant();
        }

        // Local content is read-only here. All profile I/O stays relative to the
        // assembly, even when an isolated caller supplies a separate content root.
        internal static LaunchProfile PrepareSelection(Edition edition, List<Mod> mods, bool configure,
            bool stock, XElement reviewed, string localInputRoot, out List<Mod> enabled)
        {
            var selected = stock ? new LaunchProfile(new HashSet<string>()) : ReadProfile(edition, mods, configure);
            if (configure && selected.ReviewedStart != null)
                throw new InvalidDataException(edition.Name + ": open normally once before configuring this edition.");
            if (reviewed != null) CheckReviewed(edition, mods, selected, reviewed, configure, localInputRoot);
            enabled = stock || configure ? new List<Mod>() : Resolve(edition, mods, selected.Mods);
            if (selected.ReviewedStart != null && !configure &&
                !selected.Mods.SetEquals(enabled.Select(mod => mod.Id)))
                throw new InvalidDataException(edition.Name + ": unresolved starting choices: " +
                    string.Join(", ", selected.Mods.Except(enabled.Select(mod => mod.Id))));
            return selected;
        }

        static bool LocalInputPresent(string localInputRoot, XElement row)
        {
            try
            {
                string path = Path.Combine(localInputRoot, (string)row.Attribute("path"));
                using (var input = File.OpenRead(path))
                    return Digest(input) == (string)row.Attribute("digest");
            }
            catch (IOException) { return false; }
            catch (UnauthorizedAccessException) { return false; }
        }

        static LaunchProfile ReadReviewed(Edition edition, XElement seed)
        {
            string path = ProfilePath(edition);
            try
            {
                // Even an empty or marker-free file belongs to the player. Skip
                // automatic migrations, drop-ins and inheritance from the Demo.
                return ParseProfile(File.ReadAllLines(path, new UTF8Encoding(false, true)), edition);
            }
            catch (FileNotFoundException) { }
            catch (DirectoryNotFoundException) { }

            string folder = Path.GetDirectoryName(path);
            if (Directory.Exists(folder) && Directory.EnumerateFileSystemEntries(folder).Any(p =>
                !edition.IsBetaStory || Outfits.Folders == null || Path.GetFileName(p) != Outfits.Folders[1] || !Directory.Exists(p)))
                throw new InvalidDataException(edition.Name + ": existing profile data without a selection.");
            var rows = seed.Element("rows").Value.Split('\n');
            byte[] data = Encoding.UTF8.GetBytes(string.Join("\r\n", rows) + "\r\n");
            using (var input = new MemoryStream(data))
                if (Digest(input) != (string)seed.Attribute("digest"))
                    throw new InvalidDataException(edition.Name + ": invalid starting selection.");
            var first = ParseProfile(rows, edition);
            first.ReviewedStart = data;
            return first;
        }

        static void CheckReviewed(Edition edition, List<Mod> available, LaunchProfile selected, XElement seed, bool configure, string localInputRoot)
        {
            var requested = selected.Mods;
            var missing = new HashSet<string>(requested);
            missing.ExceptWith(available.Select(mod => mod.Id));
            // Only requested items are required. A returning player's disabled
            // component is never restored or switched on to satisfy the baseline.
            foreach (var local in seed.Elements("local"))
            {
                string id = (string)local.Attribute("id");
                if (requested.Contains(id) && !local.Elements("file").All(row => LocalInputPresent(localInputRoot, row)))
                    missing.Add(id);
            }
            if (missing.Count != 0)
                throw new InvalidDataException(edition.Name + ": unresolved components: " +
                    string.Join(", ", missing.OrderBy(id => id, StringComparer.Ordinal)));
            if (!configure && requested.Contains("iii-beta-demo") == edition.IsBetaStory)
                throw new InvalidDataException(edition.Name + ": incompatible Demo mission selection. No settings changed.");
        }

        internal static void InitializeReviewed(Edition edition, byte[] data)
        {
            string path = ProfilePath(edition);
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                File.WriteAllBytes(temp, data);
                // Never replace a selection created since the read, even on a race.
                File.Move(temp, path);
            }
            finally { if (File.Exists(temp)) File.Delete(temp); }
        }

        internal static LaunchProfile ReadProfile(Edition edition, List<Mod> available, bool configure)
        {
#if RNC_STANDALONE
            if (edition.IsClean) return ModPresets.Read(edition, available);
#endif
            var home = available.Where(mod => mod.Scope == "shared" || mod.Scope == edition.Name || mod.Scope == edition.ContentPreset).ToList();
            if (PortableBeta.Active(edition))
                return PortableBeta.Selection(edition, available, configure);
            var reviewed = Reviewed(edition);
            if (reviewed != null) return ReadReviewed(edition, reviewed);
            string file = ProfilePath(edition);
            if (File.Exists(file))
            {
                var rows = File.ReadAllLines(file);
                var saved = ParseProfile(rows, edition);
                if (!edition.IsClean)
                {
                    if (!rows.Contains(TrainerMarker) && available.Any(mod => mod.NativeFeature == "trainer"))
                    {
                        // GTA 2000 already had this switch. Preserve its saved choice.
                        if (edition.Name != "GTA 2000") saved.Mods.Add(TrainerId);
                        saved.HasNewDropIns = true;
                    }
                    EnableNewDropIns(saved, home.Where(m => m.Scope == edition.Name), rows);
                    if (NativeGta2000.IsEdition(edition) && !rows.Contains(NativeGta2000.ProfileMarker))
                        NativeGta2000.AddDefaults(saved.Mods, home);
                    if (edition.Engine == "re3" && !NativeGta2000.IsEdition(edition) && !rows.Contains(StreetMusiciansMarker) &&
                        available.Any(mod => mod.Id == "valkyrie-buskers" && mod.Scope == "shared" && mod.DefaultEnabled))
                    {
                        saved.Mods.Add("valkyrie-buskers");
                        saved.HasNewDropIns = true;
                    }
                }
                if (!rows.Contains("# components-v1") && available.Any(mod => !string.IsNullOrEmpty(mod.ComponentOf)))
                {
                    var previous = new HashSet<string>(saved.Mods);
                    saved.Mods.UnionWith(home.Where(mod => previous.Contains(mod.ComponentOf)).Select(mod => mod.Id));
                    saved.HasNewDropIns = true;
                }
                if (!rows.Contains(WorldParts.Marker) && available.Any(WorldParts.IsPart))
                {
                    if (saved.Mods.Contains(NativeGta2000.Campaign))
                        saved.Mods.UnionWith(home.Where(WorldParts.IsPart).Select(m => m.Id));
                    saved.HasNewDropIns = true;
                }
                if (!rows.Contains(E3LogoMarker) && saved.Mods.Contains("iii-beta-demo") &&
                    available.Any(mod => mod.Id == "e3-logo" && mod.DefaultEnabled))
                {
                    saved.Mods.Add("e3-logo");
                    saved.HasNewDropIns = true;
                }
                if (!available.Any(mod => mod.Id == "valkyrie-modern-catalina") &&
                    available.Any(mod => mod.Id == "g2k-sa-catalina" && mod.ReplacesModernCatalina) &&
                    saved.Mods.Remove("valkyrie-modern-catalina"))
                {
                    saved.Mods.Add("g2k-sa-catalina");
                    saved.HasNewDropIns = true;
                }
                if (!rows.Contains(E3WeaponIconsMarker) && saved.Mods.Contains("iii-beta-demo") &&
                    available.Any(mod => mod.Id == "e3-weapon-icons" && mod.DefaultEnabled))
                {
                    saved.Mods.Add("e3-weapon-icons");
                    saved.HasNewDropIns = true;
                }
                if (!edition.IsClean) SelectShared(edition, available, saved, rows);
                saved.Mods.RemoveWhere(id => id.StartsWith(LooseModPrefix, StringComparison.Ordinal) &&
                    !available.Any(mod => mod.Id == id));
                if (edition.Name == "GTA 2000" && available.Any(mod => mod.Id == "valkyrie-poster-loading") &&
                    !available.Any(mod => mod.Id == "valkyrie-plain-loading"))
                    saved.Mods.Remove("valkyrie-plain-loading");
                if (configure) saved.Mods.IntersectWith(available.Select(mod => mod.Id));
                Launcher.CompleteGroups(edition, home, saved);
                SelectModels(edition, available, saved, rows);
                return saved;
            }
            var firstLaunch = new LaunchProfile(new HashSet<string>());
            if (edition.IsClean)
            {
                // Classic keeps empty defaults.
                return firstLaunch;
            }
            EnableNewDropIns(firstLaunch, home.Where(m => m.Scope == edition.Name), new string[0]);
            string primary = Launcher.Primary(edition);
            var defaultMod = home.SingleOrDefault(item => item.Id == primary);
            if (defaultMod != null)
            {
                var defaults = firstLaunch.Mods;
                defaults.Add(defaultMod.Id);
                if (edition.IsBetaStory)
                {
                    var demo = Editions.Single(preset => preset.Name == edition.ContentPreset);
                    var demoSelection = ReadProfile(demo, available, configure).Mods;
                    var localNames = new HashSet<string>(home.Where(mod => mod.Scope == edition.Name)
                        .Select(mod => mod.Name), Paths);
                    defaults.UnionWith(home.Where(mod => mod.Scope == edition.ContentPreset &&
                        !localNames.Contains(mod.Name) && (mod.AutoEnableDropIn || Launcher.Inherit(edition, mod.Id)) &&
                        demoSelection.Contains(mod.Id)).Select(mod => mod.Id));
                }
                Launcher.AddDefaults(edition, home, available, defaults);
                NativeGta2000.AddDefaults(defaults, home);
                defaults.UnionWith(home.Where(mod => !string.IsNullOrEmpty(mod.ComponentOf) && mod.DefaultEnabled && defaults.Contains(mod.ComponentOf)).Select(mod => mod.Id));
            }
            SelectShared(edition, home, firstLaunch, new string[0]);
            Launcher.CompleteGroups(edition, home, firstLaunch);
            SelectModels(edition, available, firstLaunch, new string[0]);
            return firstLaunch;
        }

        static bool IsSeenDropIn(string line)
        {
            return line.StartsWith(SeenDropIn + LooseModPrefix, StringComparison.Ordinal) &&
                ValidId(line.Substring(SeenDropIn.Length));
        }

        static void EnableNewDropIns(LaunchProfile selected, IEnumerable<Mod> available, IEnumerable<string> rows)
        {
            var seen = new HashSet<string>(rows.Select(line => line.Trim()).Where(IsSeenDropIn), StringComparer.Ordinal);
            foreach (Mod mod in available.Where(mod => mod.AutoEnableDropIn && !seen.Contains(SeenDropIn + mod.Id)))
            {
                selected.Mods.Add(mod.Id);
                selected.HasNewDropIns = true;
            }
        }

        internal static LaunchProfile ParseProfile(IEnumerable<string> source, Edition edition)
        {
            var lines = source.Select(line => line.Trim())
                .Where(line => line.Length != 0 && line != NativeGta2000.ProfileMarker && line != TrainerMarker && line != "# components-v1" && line != WorldParts.Marker && line != StreetMusiciansMarker && line != E3LogoMarker && line != E3WeaponIconsMarker && !IsSeenDropIn(line) && !SeenShared(line)).ToArray();
            // Ignore obsolete graphics choices when opening an older installation.
            var mods = lines.Where(line => !line.StartsWith("pixelgfx-preset=", StringComparison.Ordinal)).ToArray();
            if (mods.Any(line => !ValidId(line))) throw new InvalidDataException("Invalid mod for " + edition.Name);
            return new LaunchProfile(new HashSet<string>(mods));
        }

        internal static void SaveProfile(Edition edition, List<Mod> mods, LaunchProfile selected)
        {
            Resolve(edition, mods, selected.Mods);
            if (PortableBeta.Active(edition))
            {
                PortableBeta.Save(edition, selected.Mods, mods);
                return;
            }
#if RNC_STANDALONE
            if (edition.IsClean) { ModPresets.Save(mods, selected, null); return; }
#endif
            string destination = ProfilePath(edition);
            Directory.CreateDirectory(Path.GetDirectoryName(destination));
            string temporary = destination + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                var lines = selected.Mods.OrderBy(id => id, StringComparer.Ordinal).ToList();
                if (mods.Any(mod => !string.IsNullOrEmpty(mod.ComponentOf))) lines.Add("# components-v1");
                if (mods.Any(WorldParts.IsPart)) lines.Add(WorldParts.Marker);
                if (mods.Any(mod => mod.Id == "valkyrie-buskers" && mod.Scope == "shared"))
                    lines.Add(StreetMusiciansMarker);
                if (mods.Any(mod => mod.Id == "e3-logo")) lines.Add(E3LogoMarker);
                if (mods.Any(mod => mod.Id == "e3-weapon-icons")) lines.Add(E3WeaponIconsMarker);
                if (mods.Any(mod => mod.NativeFeature == "trainer")) lines.Add(TrainerMarker);
                foreach (var set in Launcher.Models(edition))
                    if (mods.Any(set.Matches)) lines.Add(SharedSeen + set.Id);
                lines.AddRange(mods.Where(m => m.Previous.Length != 0 || !string.IsNullOrEmpty(m.DefaultIn)).Select(m => SharedSeen + m.Id));
                if (NativeGta2000.IsEdition(edition) && mods.Any(NativeGta2000.IsContent)) lines.Add(NativeGta2000.ProfileMarker);
                var seen = File.Exists(destination) ? File.ReadLines(destination).Select(line => line.Trim()).Where(IsSeenDropIn)
                    : Enumerable.Empty<string>();
                var retiredMarkers = new HashSet<string>(mods.SelectMany(m => m.Previous)
                    .Select(p => SeenDropIn + (string)p.Attribute("id")));
                lines.AddRange(seen.Where(line => !retiredMarkers.Contains(line)).Concat(mods.Where(mod => mod.AutoEnableDropIn && mod.Scope == edition.Name && !edition.IsClean).Select(mod => SeenDropIn + mod.Id))
                    .Distinct().OrderBy(line => line, StringComparer.Ordinal));
                File.WriteAllLines(temporary, lines);
                if (File.Exists(destination)) File.Replace(temporary, destination, null);
                else File.Move(temporary, destination);
            }
            finally { if (File.Exists(temporary)) File.Delete(temporary); }
        }

        internal static List<Mod> Resolve(Edition edition, List<Mod> available, HashSet<string> selected)
        {
            var byId = available.ToDictionary(item => item.Id);
            var requested = new HashSet<string>(selected);
#if RNC_STANDALONE
            requested.ExceptWith(FirstLaunch.MissingPlugins);
#endif
            requested.ExceptWith(available.Where(m => m.Priority == 0).Select(m => m.Id));
            bool linked = PortableBeta.Active(edition);
#if INTEGRATED_BETA
            if (linked) requested.RemoveWhere(PortableBeta.RetiredPart);
            if (edition.IsClean) requested.RemoveWhere(id => id.StartsWith(LooseModPrefix) && !byId.ContainsKey(id));
#endif
            // An uninstalled catalog folder cannot participate in this launch. Keep its saved switch.
            var catalog = requested.Any(id => !byId.ContainsKey(id)) ? ReleaseData.Read(Root, "bundled-mods.xml") : null;
            if (catalog != null)
            {
                foreach (var row in catalog.Elements("mod"))
                {
                    string id = (string)row.Attribute("id"), scope = (string)row.Attribute("scope");
                    if (!requested.Contains(id) || byId.ContainsKey(id) ||
                        !((string)row.Attribute("engines") ?? "").Split(' ').Contains(edition.Engine)) continue;
                    string folder = (string)row.Attribute("folder");
                    if (!String.IsNullOrEmpty(folder) && !Directory.Exists(Path.Combine(Root, "modloader", scope, folder)))
                        requested.Remove(id);
                }
            }
            // The portable collection omits the private musician assets.
            if (!byId.ContainsKey("valkyrie-buskers")) requested.Remove("valkyrie-buskers");
            // Profiles remain usable if an optional model's source is removed.
            foreach (var set in Launcher.Models(edition))
                if (requested.Contains(set.Id) && (!byId.ContainsKey(set.Id) ||
                    (byId[set.Id].Scope == set.Scope && byId[set.Id].DropInAssets != null &&
                     !set.Files.All(byId[set.Id].DropInAssets.ContainsKey))))
                    requested.Remove(set.Id);
            var pending = new HashSet<string>(requested);
            NativeGta2000.SuspendIncompleteCampaign(available, pending);
            // Older presentation packs also saved the booth startup in Story.
            if (edition.IsBetaStory && !pending.Contains("iii-beta-demo")) pending.Remove("e3-startup");
            // A profile can disable a base district without losing its chosen
            // overlays. Suspend downstream consumers to a fixed point in both
            // the preview and normal launch. Unknown IDs still fail validation.
            while (pending.RemoveWhere(id => {
                Mod mod;
                if (!byId.TryGetValue(id, out mod)) return false;
                if (!String.IsNullOrEmpty(mod.Needs) && !pending.Contains(mod.Needs)) return true;
                return (linked || (edition.IsClean && edition.Engine == "re3")) &&
                    mod.Dependencies.Any(dep => byId.ContainsKey(dep) && !pending.Contains(dep));
            }) != 0) { }
            var output = new List<Mod>();
            while (pending.Count != 0)
            {
                string id = pending.OrderBy(key => key, StringComparer.Ordinal).FirstOrDefault(key =>
                {
                    Mod mod;
                    if (!byId.TryGetValue(key, out mod))
                        throw new InvalidDataException("Enabled mod is missing: " + key);
                    foreach (string dep in mod.Dependencies)
                        if (!requested.Contains(dep))
                            throw new InvalidDataException(mod.Name + " also needs " + dep + ". Disable it or enable its dependency.");
                    return mod.Dependencies.All(dep => !pending.Contains(dep));
                });
                if (id == null) throw new InvalidDataException("The selected mods have a dependency cycle.");
                output.Add(byId[id]);
                pending.Remove(id);
            }
            if (output.Select(mod => mod.GameVariant).Where(value => value.Length > 0).Distinct().Count() > 1)
                throw new InvalidDataException("Choose one game or campaign variant per profile.");
            return output;
        }

        // The bare districts were authored against older IPLs. Derive their
        // vegetation names from the original district + stripped pairs, then
        // filter the winning placements so newer roads and buildings survive.
        internal static void BareStaunton(string scratch, Mod bare, List<Mod> enabled)
        {
            var plants = new HashSet<string>(Paths);
            var paths = bare.DropInAssets.Keys.Where(k => k.EndsWith(".ipl", StringComparison.OrdinalIgnoreCase)).ToList();
            var pattern = new Regex(@"^[ \t]*\d+[, \t]+([\w_]+)[, \t]+[^\r\n]*(?:\r?\n|$)", RegexOptions.Multiline);
            var encoding = Encoding.GetEncoding(28591);
            Func<string, IEnumerable<string>> names = path => pattern.Matches(File.ReadAllText(path, encoding))
                .Cast<Match>().Select(m => m.Groups[1].Value);
            foreach (var path in paths)
            {
                var district = enabled.Single(m => bare.Dependencies.Contains(m.Id) &&
                    m.DropInAssets != null && m.DropInAssets.ContainsKey(path));
                plants.UnionWith(names(district.DropInAssets[path]).Except(names(bare.DropInAssets[path]), Paths));
            }
            foreach (var path in paths)
            {
                string target = Path.Combine(scratch, path);
                string text = File.ReadAllText(target, encoding);
                string filtered = pattern.Replace(text, m => plants.Contains(m.Groups[1].Value) ? "" : m.Value);
                if (filtered == text) continue;
                // Session files may be hard links to the original mod.
                string temp = target + ".filtered";
                File.WriteAllText(temp, filtered, encoding);
                MoveToSession(temp, target);
            }
        }

        static int StartGame(Edition edition, List<Mod> available, List<Mod> enabled, LaunchProfile selected,
                             bool vulkan, bool configure, bool stock, string spawnCar, bool prepareOnly,
                             bool delivery)
        {
            string baseline = BasePath(edition.Engine);
            string variant = enabled.Select(mod => mod.GameVariant).FirstOrDefault(value => value.Length > 0) ?? "classic";
            var dropIns = enabled.Where(mod => mod.DropInAssets != null).ToList();
            bool redDyablo = dropIns.Any(m => m.Id == "e3-red-dyablo");
            if (redDyablo)
                dropIns.RemoveAll(m => m.Id == "loose-vehicle-8cb4826603cf7797e970"); // E3 Dyablo (wingless)
            // Classic discovers no catalog, so an unset component list would keep
            // the campaign menu, HUD and font defaults. Configure an empty list.
            // Classic starts Collection as Clean re3 and never receives --stock.
            // Configure the component list anyway so retail menu, HUD and fonts stay off.
            bool components = edition.IsClean || stock || available.Any(mod => !String.IsNullOrEmpty(mod.ComponentOf));
            var active = new HashSet<string>(enabled.Select(mod => mod.Id));
            Mod gta2000Campaign = enabled.SingleOrDefault(mod => mod.Id == NativeGta2000.Campaign && NativeGta2000.IsContent(mod));
            bool nativeGta2000 = gta2000Campaign != null;
            var radioPlan = EnabledTables(edition, stock, configure).Contains("radio") ? RadioPolicy.Read() : new RadioPolicy();
            bool retailGta2000Story = nativeGta2000 && available.Any(mod => mod.Id == NativeGta2000.Story) &&
                !active.Contains(NativeGta2000.Story);
            if (retailGta2000Story) variant += "-retail-story";
            if (components && active.Contains("forever-campaign"))
                foreach (var mode in new[] { "tommy", "claude", "duo" })
                    if (!active.Contains("forever-" + mode)) variant += "-no-" + mode;
            if (components &&
                ((enabled.Any(m => m.Id == "iii-alpha-demo") && !enabled.Any(m => m.Id == "alpha-free-roam")) ||
                 (enabled.Any(m => m.Id == "vc-beta-demo") && !enabled.Any(m => m.Id == "vc-beta-missions"))))
                variant += "-world";
            variant += DropInMods.SaveSuffix(dropIns);
#if PORTABLE_BETA
            string editionProfile = PortableBeta.Folder(stock ? "Clean " + edition.Engine : edition.Name);
#else
            string editionProfile = Path.Combine(Root, "profiles", stock ? "Clean " + edition.Engine :
                delivery ? "GTA III Beta" : edition.Name);
#endif
#if INTEGRATED_BETA
            if (DirectBeta.Verify) variant = "verify-native-d3d9";
#endif
            string modProfile = delivery ? Path.GetDirectoryName(ProfilePath(edition)) : editionProfile;
            string profile = Path.Combine(editionProfile, variant);
#if RNC_STANDALONE
            BetaSession.CheckProfile(profile);
#endif
            Directory.CreateDirectory(profile);
            if (delivery) Directory.CreateDirectory(modProfile);
#if PORTABLE_BETA
            string scratch = Path.Combine(PortableBeta.User, "Sessions", stock ? "Clean" : edition.IsBetaStory ? "Story" : "Demo");
#else
            string scratch = Path.Combine(Root, ".play", stock || edition.IsClean ? edition.Engine : (Array.IndexOf(Editions, edition) + 1).ToString());
#endif
            string legacy = scratch;
#if RNC_STANDALONE
            string package = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            bool inplace = true;
#endif
            bool needsMount = edition.ContentPreset == "GTA III Beta";
#if RNC_STANDALONE
            // Mod Loader scans a top-level folder recursively. Including an
            // internal category for one saved choice would also install every
            // disabled sibling. Compose only the winners for file-bearing lists.
            if (edition.IsClean && ClassicNeedsMount(enabled)) needsMount = true;
#endif
            bool direct = needsMount && !configure && !stock &&
                BetaMount.Supported(Root, edition.Engine);
#if INTEGRATED_BETA
#if RNC_STANDALONE
            if (!direct && needsMount && !configure)
                throw new InvalidOperationException("The selected game requires the streaming plugin.");
#endif
            if (DirectBeta.Verify && !direct
#if RNC_STANDALONE
                && !edition.IsClean
#endif
                ) throw new InvalidOperationException("Verification requires the Beta mount.");
#endif
#if RNC_STANDALONE
            if (prepareOnly && !direct && !edition.IsClean)
#else
            if (prepareOnly && !direct)
#endif
                throw new InvalidOperationException("Preparing a Beta requires the streaming plugin and a normal profile.");
            if (direct) scratch = Path.Combine(Root, ".cache", "Beta", edition.IsBetaStory && !delivery ? "Story" : "Demo");
#if RNC_STANDALONE
            if (direct && edition.IsClean) scratch = Path.Combine(Root, ".cache", "Classic");
            if (!direct) scratch = Root;
#endif
            // Both upstream Windows builds reserve 128 bytes for the working directory.
            if (System.Text.Encoding.Default.GetByteCount(scratch) >= 126)
                throw new InvalidOperationException("The legacy engine needs a shorter collection path. Move the collection to a folder closer to the drive root.");
#if PORTABLE_BETA
            string runtime = Root;
            const string executable = "gta3.exe";
#else
            string runtime = Path.Combine(Root, "runtime", edition.Engine);
            string executable = edition.Engine + ".exe";
#if INTEGRATED_BETA
            // The standalone Open Beta pair ships just the GTA III host.
            if (edition.ContentPreset == "GTA III Beta" || edition.IsClean)
                executable = Path.GetFileName(Assembly.GetExecutingAssembly().Location);
#endif
#endif
#if RNC_STANDALONE
            if (!File.Exists(Assembly.GetExecutingAssembly().Location))
#else
            if (!File.Exists(Path.Combine(runtime, executable)))
#endif
                throw new FileNotFoundException("Missing pinned engine: " + executable);
            bool useNativeReload = enabled.Any(mod => mod.NativeFeature == "manual-reload");
            bool useBeta = enabled.Any(mod => mod.NativeFeature == "iii-beta-demo");
            bool useAlpha = enabled.Any(mod => mod.NativeFeature == "iii-alpha-demo");
            bool useMasks = enabled.Any(mod => mod.NativeFeature == "masks-campaign");
            bool useForever = enabled.Any(mod => mod.NativeFeature == "forever-campaign");
            var pixelModule = enabled.SingleOrDefault(mod => mod.NativeFeature == PixelGfx.ModId);
            var availablePixel = pixelModule;
#if INTEGRATED_BETA
            // The shared Collection can still ship PixelGFX for other games.
            // Do not stage a standby module or touch its settings in Open Beta.
            if (!PortableBeta.Active(edition))
#endif
            if (availablePixel == null && !stock && !configure)
                availablePixel = available.FirstOrDefault(m => m.NativeFeature == PixelGfx.ModId &&
                    File.Exists(Path.Combine(Path.GetDirectoryName(m.AssetRoot), "native", "PixelGFX.val")));
            var pixelPath = Path.Combine(Path.GetDirectoryName(ProfilePath(edition)), "PixelGFX.ini");
            var pixelSettings = PixelGfx.Settings(availablePixel, pixelPath);
            bool useModMenu = !stock;
#if RNC_STANDALONE
            DirectBeta.Loading(DirectBeta.Step.Mods);
            // Catalog labels and membership depend on the resolved profile,
            // not the mounted files. Defer all output until the mount is ready.
            BetaMount mount;
            var pendingCatalog = useModMenu && !prepareOnly ? System.Threading.Tasks.Task.Run(
                () => CollectionModProfile.PrepareCatalog(edition, available, selected)) : null;
#endif
#if PORTABLE_BETA
            using (BetaSession.Lock(legacy))
#endif
            using (File.Open(Path.Combine(modProfile, "session.lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None))
#if RNC_STANDALONE
            using (var pending = BeginMount(scratch, editionProfile, direct, available, out mount))
#endif
            {
#if PORTABLE_BETA
                BetaSession.Recover(legacy, editionProfile);
#elif RNC_STANDALONE
                BetaSession.RecoverPlay(legacy, editionProfile);
#else
                if (Directory.Exists(legacy))
                    throw new InvalidOperationException("An interrupted session still has local files at " + legacy);
#endif
                var files = new Dictionary<string, string>(Paths);
#if !PORTABLE_BETA
                if (edition.Engine == "re3" && BetaOriginal.Original != null)
                {
                    // Ignore the retail executable, ASIs and other root files.
                    foreach (string folder in GameFolders)
                        AddTree(files, baseline, Path.Combine(baseline, folder), AssetFile);
                }
                else
#endif
                    AddTree(files, baseline, baseline, BaseFile);
#if PORTABLE_BETA
                string resources = Path.Combine(Root, @"modloader\.data\resources");
                foreach (string folder in new[] { "models", "data", "TEXT" })
                    AddTree(files, resources, Path.Combine(resources, folder), BaseFile);
                files["gamecontrollerdb.txt"] = Path.Combine(resources, "gamecontrollerdb.txt");
                foreach (string file in new[] { executable, "modloader.asi", "OpenAL32.dll",
                    "libmpg123-0.dll", @"modloader\.data\config.ini" })
                    files[file] = Path.Combine(Root, file);
                AddTree(files, Root, Path.Combine(Root, @"modloader\.data\plugins"), BaseFile);
#else
                StageRuntime(files, runtime, edition.Engine);
                // Never mount the other name of the desktop host as game data.
                if (edition.Engine == "re3")
                    files.Remove(Paths.Equals(executable, "gta3.exe") ? "re3.exe" : "gta3.exe");
                if (direct)
                {
                    // A previous standalone run can leave settings and logs next
                    // to the host. Never treat userfiles as mountable game data.
                    foreach (var path in files.Keys.Where(k => k.StartsWith(@"userfiles\", StringComparison.OrdinalIgnoreCase)).ToList())
                        files.Remove(path);
                }
#if INTEGRATED_BETA
#if RNC_STANDALONE
                // Ignore stale top-level binaries in caches made by the older launcher.
                foreach (string key in files.Keys.Where(k => Path.GetFileName(k) == k &&
                    new[] { ".exe", ".asi", ".dll" }.Contains(Path.GetExtension(k), Paths)).ToList())
                    files.Remove(key);
#else
                if (direct) files.Remove(executable);
#endif
                string symbolSheet = null;
                string sourceFont;
                // Some Steam installs have an HD replacement. Look only for the
                // exact clean import, locally or in a nearby Collection. Never
                // bundle the original atlas or write to the source installation.
                if (direct && !edition.IsClean && !stock && !configure && files.TryGetValue(FontFile, out sourceFont) &&
                    new FileInfo(sourceFont).Length == 5508520 &&
                    Hash(sourceFont) == "960E29A6A00EBF2278E7024A3195EA66A7416010B1825545CF72D4105B2D499A")
                {
                    var libraries = new[] {
                        Root, Path.GetFullPath(Path.Combine(Root, @"..\GTA Forever Collection")),
                        Path.Combine(Path.GetPathRoot(Root), @"Games\GTA Forever Collection")
                    };
                    foreach (string library in libraries.Distinct(Paths))
                    {
                        string imported = Path.Combine(library, @"shared\GTA III", FontFile);
                        if (!File.Exists(imported) || new FileInfo(imported).Length != 1379752 ||
                            Hash(imported) != "D037658489B87D270C80DE89D607CEAEDDC0C6DA28D727706B39F3AEF9A6A59D")
                            continue;
                        symbolSheet = sourceFont;
                        files[FontFile] = imported;
                        break;
                    }
                }
#endif
#endif
                if (vulkan)
                {
                    string translator = Path.Combine(Root, "renderers", edition.Name, "vulkan", "d3d9.dll");
                    if (!File.Exists(translator))
                        throw new FileNotFoundException("The optional GTA 2000 Vulkan runtime is missing.", translator);
                    files["d3d9.dll"] = translator;
                }
                const string configPath = @"modloader\.data\config.ini";
                string savedLoaderConfig = Path.Combine(modProfile, "modloader.ini");
                if (!stock && File.Exists(savedLoaderConfig)) files[configPath] = savedLoaderConfig;
                var modFiles = new Dictionary<string, string>(Paths);
                var owners = new Dictionary<string, Mod>(Paths);
                bool otherStoryScreens = false;
                var reusedImages = new Dictionary<string, ArchiveReuse>(Paths);
                var reusedDirectories = new HashSet<string>(Paths);
                foreach (Mod mod in ModPriorities.Ordered(enabled).Reverse())
                {
                    // Basic Money Font draws natively. Its legacy dictionary
                    // would also change every menu, subtitle and heading.
                    if (mod.DropInAssets != null || mod.Id == "e3-fonts") continue;
#if PORTABLE_BETA
                    if (mod.Id == StoryLoading.Id) continue; // Generated from the clean import below.
#endif
                    var overlay = new Dictionary<string, string>(Paths);
                    AddTree(overlay, mod.AssetRoot, mod.AssetRoot, NativeGta2000.IsContent(mod) ? (Func<string, bool>)NativeRootAsset : AssetFile);
                    if (NativeGta2000.IsContent(mod))
                    {
                        string payload = Path.GetDirectoryName(mod.AssetRoot);
                        if (!mod.LooseNative) payload = Path.Combine(payload, "native");
                        var mounted = new Dictionary<string, string>(Paths);
                        AddTree(mounted, payload, payload, NativeModAsset);
                        if (mod.Id == NativeGta2000.Campaign)
                        {
                            string foundation = Path.Combine(Path.GetDirectoryName(mod.AssetRoot), "foundation");
                            var baseFiles = new Dictionary<string, string>(Paths);
                            AddTree(baseFiles, foundation, foundation, NativeModAsset);
                            foreach (var file in baseFiles)
                            {
                                string family = file.Key.Split(Path.DirectorySeparatorChar)[0];
                                if ((family == "alpha-edition-assets" || family == "valkyrie-sa-characters") &&
                                    !enabled.Any(m => m.NativeFolder == family || m.MountAs == family)) continue;
                                overlay.Add(Path.Combine("modloader", file.Key), file.Value);
                            }
                            // The foundation already has its own virtual paths.
                            foreach (string key in mounted.Keys.Where(key => key.StartsWith("foundation" + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase)).ToList())
                                mounted.Remove(key);
                        }
                        if (mounted.Count == 0) throw new InvalidDataException("Missing native files for " + mod.Name);
                        foreach (var file in mounted)
                            overlay.Add(NativeAssetPath(mod.NativeFolder, file.Key), file.Value);
                        // Without the GTA 2000 world, the stock dial opens the ordinary station paths.
                        if (mod.Id == radioPlan.CutComponent && !nativeGta2000)
                            foreach (string station in radioPlan.Cuts.Select(name => Path.Combine("audio", name)))
                            {
                                string recording;
                                if (mounted.TryGetValue(station, out recording)) overlay[station] = recording;
                            }
                    }
                    if (!String.IsNullOrEmpty(mod.MountAs))
                    {
                        var mounted = new Dictionary<string, string>(Paths);
                        string folder = Path.GetDirectoryName(mod.AssetRoot);
                        AddTree(mounted, folder, folder, key => !key.StartsWith(@"parts\",StringComparison.OrdinalIgnoreCase) && NativeModAsset(key));
                        foreach (var file in mounted)
                            overlay.Add(NativeAssetPath(mod.MountAs, file.Key), file.Value);
                    }
                    if (mod.Id == radioPlan.Provider)
                    {
                        string fallback = Path.Combine("modloader", radioPlan.Provider, "fallback", radioPlan.Filename);
                        string source;
                        if (overlay.TryGetValue(fallback, out source))
                        {
                            overlay.Remove(fallback);
                            overlay.Add(Path.Combine("modloader", radioPlan.Resources, "audio", radioPlan.Filename), source);
                        }
                    }
                    if (overlay.Count == 0 && mod.NativeFeature.Length == 0 && String.IsNullOrEmpty(mod.ComponentOf)
                        && !BetaJobs.Composed(mod.Id))
                        throw new InvalidDataException("No supported assets in " + mod.Name);
                    if (mod.Id == NativeGta2000.Campaign) WorldParts.RemoveLegacyOverlay(Root,mod,overlay);
                    ValidateImagePairs(mod, overlay);
                    foreach (var file in overlay)
                    {
                        // A lower-priority pack could become the winner when blue is disabled.
                        if (edition.IsBetaStory && mod.Id != "story-blue-loading" &&
                            file.Key.StartsWith(@"txd\loadsc", StringComparison.OrdinalIgnoreCase))
                            otherStoryScreens = true;
                        if (owners.ContainsKey(file.Key)) continue;
                        modFiles.Add(file.Key, file.Value);
                        owners.Add(file.Key, mod);
                    }
                    foreach (ArchiveReuse archive in mod.ReusedArchives)
                    {
                        if (!overlay.ContainsKey(archive.RelativeImage) || !overlay.ContainsKey(archive.RelativeDirectory))
                            throw new InvalidDataException(mod.Name + " is missing the IMG/DIR delta for " + archive.RelativeImage);
                        if (owners[archive.RelativeImage] != mod) continue;
                        reusedImages.Add(archive.RelativeImage, archive);
                        reusedDirectories.Add(archive.RelativeDirectory);
                    }
                }
                // Preserve both inputs for single-file replacements whose native reader can
                // reload safely. Other overlays retain their normal precedence.
                var liveFiles = new Dictionary<string, string[]>();
                if (!stock && !configure)
                {
                    foreach (var mod in available)
                    {
                        string relative;
                        if ((mod.Id == "g2k-hud" || mod.Id == "g2k-fonts") && !nativeGta2000) continue;
                        if (mod.Id == "alpha-ped-behaviour")
                        {
                            var inputs = new List<string>();
                            foreach (string file in new[] { "ped.dat", "pedstats.dat", "pedgrp.dat" })
                            {
                                string src, winner, key = Path.Combine("data", file);
                                string packFile = Path.Combine(mod.AssetRoot, key);
                                if (!files.TryGetValue(key, out src) || !File.Exists(packFile) ||
                                    (modFiles.TryGetValue(key, out winner) && !Paths.Equals(winner, packFile)) ||
                                    dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), file)))) break;
                                inputs.Add(src);
                                inputs.Add(packFile);
                            }
                            if (inputs.Count == 6) liveFiles.Add(mod.Id, inputs.ToArray());
                            continue;
                        }
                        switch (mod.Id)
                        {
                            case "alpha-weather": case "vc-beta-weather": relative = @"data\timecyc.dat"; break;
                            case "g2k-hud": case "alpha-hud": case "vc-beta-hud": case "forever-hud": relative = @"models\hud.txd"; break;
                            case "alpha-fonts": case "g2k-fonts": case "forever-fonts": relative = @"models\fonts.txd"; break;
                            case "forever-menu": relative = @"models\forever_ui.txd"; break;
                            case "forever-radar": relative = @"models\forever_radar.txd"; break;
                            case "vc-beta-flash": relative = @"audio\flash.adf"; break;
                            case "vc-beta-menu": relative = @"models\fronten2.txd"; break;
                            case "alpha-radar": relative = @"models\gta3d_map.txd"; break;
                            case "alpha-particles": case "vc-beta-particles": relative = @"models\particle.txd"; break;
                            case "alpha-car-colors": relative = @"data\carcols.dat"; break;
                            case "alpha-handling": case "e3-handling": relative = @"data\handling.cfg"; break;
                            case "beta-pager-help": relative = @"data\pagerhelp.dat"; break;
                            case "e3-loading": relative = @"txd\loadsc0.txd"; break;
                            case "vc-beta-loading": relative = @"txd\intro4.txd"; break;
                            default: continue;
                        }
                        string original, overlay;
                        string replacement = mod.Id == "g2k-hud" || mod.Id == "g2k-fonts"
                            ? Path.Combine(Path.GetDirectoryName(mod.AssetRoot), "shared", relative)
                            : Path.Combine(mod.AssetRoot, relative);
                        bool privateDictionary = mod.Id == "forever-menu" || mod.Id == "forever-radar" ||
                            mod.Id == "alpha-radar" || mod.Id == "beta-pager-help";
                        if ((!files.TryGetValue(relative, out original) && !privateDictionary) || !File.Exists(replacement) ||
                            (modFiles.TryGetValue(relative, out overlay) && !Paths.Equals(overlay, replacement)) ||
                            dropIns.Any(m => !(mod.Id == "e3-handling" && m.Id == mod.Id) &&
                                m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), Path.GetFileName(relative))))) continue;
                        if (mod.Id == "alpha-particles")
                        {
                            const string config = @"data\particle.cfg";
                            string donor, winner;
                            string custom = Path.Combine(mod.AssetRoot,config);
                            if (files.TryGetValue(config,out donor) && File.Exists(custom) &&
                                (!modFiles.TryGetValue(config,out winner) || Paths.Equals(winner,custom)) &&
                                !dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k),"particle.cfg"))))
                                liveFiles.Add(mod.Id,new[] {original,replacement,donor,custom});
                        }
                        else if (mod.Id == "alpha-fonts")
                        {
                            string widths = Path.Combine(mod.AssetRoot, @"data\fonts.dat");
                            if (!File.Exists(widths) || dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), "fonts.dat")))) continue;
                            liveFiles.Add(mod.Id, new[] { original, replacement, widths });
                        }
                        else liveFiles.Add(mod.Id, new[] { original, replacement });
                    }
                }
                var baseSkins = files.Where(f => SkinBitmap(f.Key)).ToDictionary(f => f.Key, f => f.Value, Paths);
                var originalGeneric = files.Where(p => new[] {"weapons.dff","weapons.col","weapon.dat","wheels.dff","wheels.txd","carcols.dat"}.Contains(Path.GetFileName(p.Key),Paths))
                    .ToDictionary(p=>p.Key,p=>p.Value,Paths);
#if INTEGRATED_BETA
                var baseProviders = new Dictionary<string, string>(files, Paths);
#endif
                foreach (var file in modFiles) files[file.Key] = file.Value;
                if (components && useAlpha && !active.Contains("alpha-free-roam"))
                    files[@"data\main.scm"] = Path.Combine(runtime, "data", "main_freeroam.scm");
                if (components && active.Contains("vc-beta-demo") && !active.Contains("vc-beta-missions"))
                    files[@"data\main.scm"] = Path.Combine(runtime, "data", "freeroam_miami.scm");

                if (retailGta2000Story)
                {
                    NativeGta2000.SelectRetailStory(baseline, gta2000Campaign, files);
                    reusedImages.Remove(@"anim\cuts.img");
                    reusedDirectories.Remove(@"anim\cuts.dir");
                }
                if (components && useForever && !active.Contains("forever-tommy"))
                    files[@"data\main.scm"] = Path.Combine(runtime, "data", "freeroam_miami.scm");
                var handles = new List<FileStream>();
                string saves = Path.Combine(profile, "userfiles");
#if INTEGRATED_BETA
                // Model slots and archive indices are established before streaming.
                // Reserve the installed Story contact's private resources even when
                // the job is off. Its service, pickups and script logic remain gated.
                if (direct && edition.IsBetaStory && !active.Contains("beta-darkel"))
                {
                    var contact = available.SingleOrDefault(m => m.Id == "beta-darkel");
                    if (contact != null)
                    {
                        var reserved = new Dictionary<string, string>(Paths);
                        AddTree(reserved, contact.AssetRoot, contact.AssetRoot, AssetFile);
                        foreach (var item in reserved)
                            if (!files.ContainsKey(item.Key) &&
                                (item.Key.StartsWith(@"anim\beta-darkel\", StringComparison.OrdinalIgnoreCase) ||
                                 item.Key.StartsWith(@"models\betadk.", StringComparison.OrdinalIgnoreCase)))
                                files.Add(item.Key, item.Value);
                    }
                }
#endif
                string sessionSaves = Path.Combine(scratch, "userfiles");
#if RNC_STANDALONE
                sessionSaves = Path.Combine(package, "userfiles", stock || edition.IsClean ? "classic" :
                    delivery ? "demo" : "story");
                FirstLaunch.MigrateSaves(sessionSaves, saves, Root);
                saves = sessionSaves;
                if (edition.IsClean && Path.GetFileName(sessionSaves) == "classic" && !configure && !DirectBeta.Verify &&
                    !ModPresets.ConfirmSaves(sessionSaves, enabled,
                        message => MessageBox.Show(message, "Race'n'Chase - Save compatibility",
                            MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) == DialogResult.Yes))
                    return 0;
#endif
                bool betaWeaponHudStaged = false;
                var interfaceParts = !stock && !configure && PortableBeta.Active(edition)
                    ? BetaInterfaceParts(edition, available, enabled) : new List<Mod>();
#if !RNC_STANDALONE
                BetaMount mount = direct ? new BetaMount(scratch, editionProfile) : null;
#endif
                try
                {
                    bool reuse = direct && mount.Open(files, available, enabled, modProfile, handles, out betaWeaponHudStaged,
                        String.Join("|", interfaceParts.Select(m => m.Id)));
#if PORTABLE_BETA
                    if (reuse && !prepareOnly && edition.IsBetaStory && active.Contains(StoryLoading.Id) &&
                        !owners.Keys.Concat(dropIns.SelectMany(m => m.DropInAssets.Keys)).Any(key =>
                            Path.GetFileName(key).StartsWith("loadsc", StringComparison.OrdinalIgnoreCase)))
                        StoryLoading.Shuffle(scratch);
#endif
                    if (!reuse)
                    {
#if RNC_STANDALONE
                        // Classic reads the prepared cache and DataPath in place.
                        // Copying the file tree into that cache fails on the next
                        // launch when particle.cfg and the other staged files remain.
                        if (inplace && !direct)
                        {
                            Directory.CreateDirectory(scratch);
                            string stagedConfig = BetaAssets.CheckedPath(scratch, configPath.Replace('\\', '/'));
                            string configSource;
                            if (files.TryGetValue(configPath, out configSource) && !MatchesStagedFile(configSource, stagedConfig))
                            {
                                Directory.CreateDirectory(Path.GetDirectoryName(stagedConfig));
                                File.Copy(configSource, stagedConfig, true);
                            }
                            // The prepared cache still holds the full Mod Loader library.
                            // Classic must load only the enabled folders, otherwise Beta
                            // Menu Colours replaces menu.txd and the GTA logo draws blank.
                            StageClassicPlugins(scratch, files);
                            StageInPlaceLoader(scratch, enabled, availablePixel != null);
                            StageClassicSwitches(scratch, edition, available, active, files, handles, liveFiles);
                        }
                        else
                        {
#endif
                        Directory.CreateDirectory(scratch);
#if PORTABLE_BETA
                        var blue = edition.IsBetaStory && !stock && !configure
                            ? enabled.SingleOrDefault(m => m.Id == StoryLoading.Id) : null;
                        var loading = blue == null ? null : new StoryLoading(blue.AssetRoot, baseline);
#endif
#if RNC_STANDALONE
                        int stagedFiles = 0;
#endif
                        foreach (var file in files)
                        {
#if RNC_STANDALONE
                            DirectBeta.Loading(DirectBeta.Step.Mods, stagedFiles++, files.Count);
#endif
                            if (reusedDirectories.Contains(file.Key)) continue;
                            string target = Path.Combine(scratch, file.Key);
                            Directory.CreateDirectory(Path.GetDirectoryName(target));
#if PORTABLE_BETA
                            if (loading != null && loading.Write(file.Key, target, blue, owners)) continue;
#endif
                            ArchiveReuse reused;
                            if (reusedImages.TryGetValue(file.Key, out reused))
                                reused.Build(file.Value, target, BasePath);
                            else if (File.Exists(target)) { }
                            else if (!RestoreFrontendText(file.Key, file.Value, runtime, modFiles, target) &&
                                     !((Under(file.Value, baseline) || SharedMedia(file.Key) || (direct && BetaMount.Linkable(file.Key))) && LockAndLink(file.Value, target, handles)))
                                File.Copy(file.Value, target);
                        }
                        if (!stock && !configure && edition.IsBetaStory && !otherStoryScreens && PortableBeta.Active(edition))
                            StageStoryLoading(scratch, baseline, available.SingleOrDefault(m => m.Id == "story-blue-loading"),
                                active.Contains("story-blue-loading"), owners, dropIns, handles);
                        foreach (var entry in liveFiles)
                        {
                            string folder = Path.Combine(scratch, "collection-live", entry.Key);
                            Directory.CreateDirectory(folder);
                            for (int i = 0; i < entry.Value.Length; ++i)
                            {
                                if (entry.Value[i] == null) continue;
                                string variantName = i == 2 ? "widths.dat" : (i == 0 ? "off" : "on");
                                if (entry.Key == "alpha-ped-behaviour")
                                    variantName = (i % 2 == 0 ? "off-" : "on-") + new[] { "ped.dat", "pedstats.dat", "pedgrp.dat" }[i / 2];
                                if (entry.Key == "alpha-particles" && i >= 2) variantName = i == 2 ? "off.cfg" : "on.cfg";
                                if (entry.Key == "vc-beta-flash") variantName += ".adf";
                                string dest = Path.Combine(folder, variantName);
                                if (!LockAndLink(entry.Value[i], dest, handles)) File.Copy(entry.Value[i], dest);
                            }
                        }
                        if (!stock && !configure && PortableBeta.Active(edition))
                        {
                            var colours = available.FirstOrDefault(m => m.Id == BetaMenuColours);
                            string overlay;
                            const string menu = @"models\menu.txd";
                            if (colours != null && colours.DropInAssets != null && colours.DropInAssets.Count == 1 &&
                                colours.DropInAssets.TryGetValue(@"texture-overlays\" + menu, out overlay) &&
                                !modFiles.ContainsKey(menu) && File.Exists(Path.Combine(scratch, menu)) &&
                                !dropIns.Any(m => m.Id != BetaMenuColours && m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), "menu.txd"))))
                            {
                                string dir = Path.Combine(scratch, "collection-live", BetaMenuColours);
                                Directory.CreateDirectory(dir);
                                LinkOrCopy(Path.Combine(scratch, menu), Path.Combine(dir, "off"), handles);
                                LinkOrCopy(Path.Combine(scratch, menu), Path.Combine(dir, "on"), handles);
                                DropInMods.MergeTextureOverlays(Path.Combine(dir, "on"), new List<string> { overlay });
                            }
                        }
                        if (useForever && !configure)
                        {
                            foreach (var mod in available.Where(m => m.Id == "forever-travel" || m.Id == "forever-cabin"))
                            {
                                if (!Directory.Exists(mod.AssetRoot)) continue;
                                var assets = Directory.GetFiles(mod.AssetRoot, "*", SearchOption.AllDirectories);
                                if (assets.Length == 0 || assets.Any(f => {
                                    string other, key = f.Substring(mod.AssetRoot.Length + 1);
                                    return (files.TryGetValue(key,out other) && !Paths.Equals(f,other)) ||
                                        dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), Path.GetFileName(key))));
                                })) continue;
                                foreach (string file in assets)
                                {
                                    string target = Path.Combine(scratch, file.Substring(mod.AssetRoot.Length + 1));
                                    if (File.Exists(target)) continue;
                                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                                    if (!LockAndLink(file, target, handles)) File.Copy(file,target);
                                }
                                Directory.CreateDirectory(Path.Combine(scratch, "collection-live", mod.Id));
                            }
                        }
                        if (edition.Engine == "reVC" && !stock && !configure)
                            StageSkinBitmaps(scratch, available, active, baseSkins, modFiles, dropIns, handles);
                        if (!stock && !configure && edition.Engine == "re3")
                            StageAppearanceSwitches(scratch, edition, available, active, files, handles);
                        // The campaign loading service builds its shuffle bag at startup.
                        // Give it the same installed art for both starting switch positions.
                        if (nativeGta2000 && !configure && !active.Contains("valkyrie-poster-loading"))
                        {
                            var poster = available.FirstOrDefault(m => m.Id == "valkyrie-poster-loading");
                            if (poster != null)
                            {
                                string source = Path.GetDirectoryName(poster.AssetRoot);
                                if (!poster.LooseNative) source = Path.Combine(source, "native");
                                source = Path.Combine(source, "screens");
                                if (Directory.Exists(source))
                                {
                                    string dest = Path.Combine(scratch, "modloader", poster.NativeFolder, "screens");
                                    Directory.CreateDirectory(dest);
                                    foreach (var file in Directory.GetFiles(source, "*.txd"))
                                    {
                                        string target = Path.Combine(dest, Path.GetFileName(file));
                                        if (!LockAndLink(file, target, handles)) File.Copy(file, target);
                                    }
                                }
                            }
                        }
                        if (nativeGta2000 && !configure)
                        {
                            var cut = available.FirstOrDefault(m => m.Id == radioPlan.CutComponent);
                            if (cut != null)
                            {
                                string folder = Path.GetDirectoryName(cut.AssetRoot);
                                if (!cut.LooseNative) folder = Path.Combine(folder, "native");
                                foreach (string name in radioPlan.Cuts)
                                {
                                    string original, relative = Path.Combine("audio", name);
                                    string replacement = Path.Combine(folder, relative);
                                    if (!files.TryGetValue(relative, out original) || !File.Exists(replacement) ||
                                        dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), name)))) continue;
                                    foreach (bool on in new[] { false, true })
                                    {
                                        string source = on ? replacement : original;
                                        string dest = Path.Combine(scratch, "collection-cut-radio", on ? "on" : "off", name);
                                        Directory.CreateDirectory(Path.GetDirectoryName(dest));
                                        if (!LockAndLink(source, dest, handles)) File.Copy(source, dest);
                                    }
                                }
                            }
                        }
                        // The dial opens each station on demand. Make installed broadcasts that
                        // started off available without exposing them to the native startup scan.
                        if (nativeGta2000 && useModMenu && !configure && radioPlan.Folder != null)
                        {
                            foreach (var station in available.Where(m => !active.Contains(m.Id) &&
                                (m.NativeFolder == radioPlan.Folder || m.MountAs == radioPlan.Folder)))
                            {
                                string folder = Path.GetDirectoryName(station.AssetRoot);
                                if (!station.LooseNative && station.NativeFolder == radioPlan.Folder)
                                    folder = Path.Combine(folder, "native");
                                string audio = Path.Combine(folder, "audio");
                                if (!Directory.Exists(audio)) continue;
                                foreach (string file in Directory.GetFiles(audio))
                                {
                                    string extension = Path.GetExtension(file);
                                    if (!extension.Equals(".mp3", StringComparison.OrdinalIgnoreCase) &&
                                        !extension.Equals(".wav", StringComparison.OrdinalIgnoreCase)) continue;
                                    string standby = Path.Combine(scratch, "collection-radio", Path.GetFileName(file));
                                    Directory.CreateDirectory(Path.GetDirectoryName(standby));
                                    if (!LockAndLink(file, standby, handles)) File.Copy(file, standby);
                                }
                            }
                        }
                        if (nativeGta2000 && !configure)
                        {
                            var radar = available.FirstOrDefault(m => m.Id == "g2k-radar");
                            if (radar != null)
                            {
                                string folder = Path.Combine(Path.GetDirectoryName(radar.AssetRoot), "world", "models");
                                string image = Path.Combine(folder,"core-radar.img"), map = Path.Combine(folder,"campaign_map.txd");
                                if (File.Exists(image) && File.Exists(Path.ChangeExtension(image,".dir")) && File.Exists(map) &&
                                    !dropIns.Any(m => m.DropInAssets.Keys.Any(k => Path.GetFileName(k).StartsWith("radar",StringComparison.OrdinalIgnoreCase) ||
                                        Paths.Equals(Path.GetFileName(k),"campaign_map.txd") || Paths.Equals(Path.GetFileNameWithoutExtension(k),"core-radar"))))
                                {
                                    string dir = Path.Combine(scratch,"collection-live","g2k-radar");
                                    Directory.CreateDirectory(dir);
                                    ArchiveReuse.ExtractRadarTiles(image,dir);
                                    string target = Path.Combine(dir,"on");
                                    if (!LockAndLink(map,target,handles)) File.Copy(map,target);
                                }
                            }
                        }
                        if (nativeGta2000) WorldParts.Stage(Root,scratch,baseline,gta2000Campaign,available,active,BasePath,files,dropIns,handles);
                        if (retailGta2000Story) NativeGta2000.StageRetailStoryText(scratch, baseline);
                        else if (nativeGta2000 && active.Contains(NativeGta2000.Story))
                            FrontendText.StageCampaignHelp(scratch, gta2000Campaign.NativeFolder);
                        if (nativeGta2000) NativeGta2000.StageMounts(scratch, gta2000Campaign, enabled);
                        if(!stock && !configure && !nativeGta2000)
                            StageGenericModelPacks(scratch,available,originalGeneric,modFiles,dropIns,handles);
                        if (!stock && !configure && edition.IsBetaStory)
                            StageOutfits(scratch, edition, handles);
                        var betaActor = available.FirstOrDefault(m => Outfits.Player != null && m.Id == Outfits.Player[1]);
                        if (!stock && !configure && betaActor != null && (direct || useBeta || active.Contains(betaActor.Id)))
                            StageBetaPlayer(scratch,betaActor,modFiles,dropIns);
                        var betaLogo = available.FirstOrDefault(m => m.Id == "e3-logo");
                        // The live switch also needs the texture after starting with the logo off.
                        if ((useBeta || edition.IsBetaStory) && !stock && !configure && betaLogo != null)
                        {
                            const string relative = @"collection-live\e3-logo\logo.txd";
                            string source = Path.Combine(betaLogo.AssetRoot, relative);
                            string target = Path.Combine(scratch, relative);
                            if (!File.Exists(target) && File.Exists(source))
                            {
                                Directory.CreateDirectory(Path.GetDirectoryName(target));
                                if (!LockAndLink(source, target, handles)) File.Copy(source, target);
                            }
                        }
                        var betaWeapons = available.FirstOrDefault(m => m.Id == "e3-weapon-icons");
                        bool sharedHud = !stock && !configure &&
                            !modFiles.ContainsKey(@"models\hud.txd") &&
                            !dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), "hud.txd")));
                        if (sharedHud && interfaceParts.Count != 0 && !modFiles.ContainsKey(@"models\fonts.txd") &&
                            !dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), "fonts.txd"))))
                            StageBetaInterface(scratch, interfaceParts, enabled, handles);
                        // Compose the contacts first so both live icon-switch states keep the same radar.
                        bool betaAssets = edition.ContentPreset == "GTA III Beta" || (edition.IsClean && direct);
                        if (sharedHud && betaAssets && active.Contains("e3-mission-portraits"))
                        {
                            var portraits = enabled.Single(m => m.Id == "e3-mission-portraits");
                            string hud = Path.Combine(scratch, @"models\hud.txd");
                            string composed = hud + "." + Guid.NewGuid().ToString("N") + ".tmp";
                            try
                            {
                                BetaWeaponIcons.Merge(hud, Path.Combine(portraits.AssetRoot, @"models\e3-mission-portraits.txd"), composed, allowDarkel: true);
                                MoveToSession(composed, hud);
                            }
                            finally { if (File.Exists(composed)) File.Delete(composed); }
                        }
                        if (sharedHud && betaAssets)
                            BetaJobs.StageHud(scratch, enabled);
                        if (sharedHud && (useBeta || ((edition.IsBetaStory || betaAssets) && active.Contains("e3-weapon-icons"))) && betaWeapons != null)
                        {
                            const string relative = @"collection-live\e3-weapon-icons";
                            string source = Path.Combine(betaWeapons.AssetRoot, relative, "icons.txd");
                            string hud = Path.Combine(scratch, @"models\hud.txd");
                            string stage = Path.Combine(scratch, relative);
                            Directory.CreateDirectory(stage);
                            LinkOrCopy(hud, Path.Combine(stage, "off"), handles);
                            string custom = Path.Combine(stage, "on");
                            BetaWeaponIcons.Merge(hud, source, custom);
                            if (active.Contains(betaWeapons.Id)) ReplaceFile(custom, hud, sessionOnly: true);
                            betaWeaponHudStaged = true;
                        }
                        // Player replacements layer over the bundled model slots.
                        var streamed = edition.Engine == "re3" && !stock && !configure && available.Any(IsAlphaModelPack)
                            ? StageAlphaModels(scratch, available, active, dropIns, handles)
                            : new HashSet<string>();
                        if ((edition.IsBetaStory || (edition.IsClean && direct)) && !stock && !configure && active.Contains("beta-joey"))
                            BetaJobs.StageJoey(scratch, enabled.Single(m => m.Id == "beta-joey"), dropIns);
                        var detachedImages = new HashSet<string>(Paths);
                        var bare = PortableBeta.Active(edition) ? dropIns.Find(m => m.Id == "e3-bare-staunton") : null;
                        if (bare != null) dropIns[dropIns.IndexOf(bare)] = bare.WithoutPlacements();
                        foreach (var group in ModPriorities.Ordered(dropIns.Where(m => !streamed.Contains(m.Id)))
                            .GroupBy(m => m.Priority))
                            DropInMods.Apply(scratch, edition, nativeGta2000, useForever, files.Keys, group.ToList(), owners, detachedImages, mount, handles);
                        if (bare != null) BareStaunton(scratch, bare, enabled);
                        // Campus Story Heights supplies the final SCM through a drop-in.
                        if ((edition.IsBetaStory || (edition.IsClean && direct && !useBeta)) && !stock && !configure)
                        {
                            BetaJobs.StageScript(scratch, enabled);
                            if (delivery)
                                BetaJobs.StageDelivery(scratch, available.Single(m => m.Id == "iii-beta-demo").AssetRoot);
                        }
#if PORTABLE_BETA
                        // Only the resolved native mounts belong in the session.
                        File.WriteAllLines(Path.Combine(scratch, @"modloader\modloader.ini"),
                            new[] { "[Folder.Config]", "Profile=Default", "[Profiles.Default.Config]",
                                    "IgnoreAllMods=false", "ExcludeAllMods=false" }, new UTF8Encoding(false));
#endif
                        ModPriorities.StageNative(scratch, enabled);
                        if (redDyablo) UseEmbeddedInfernusWheels(scratch);
                        Directory.CreateDirectory(Path.Combine(scratch, "mp3"));
                        Directory.CreateDirectory(Path.Combine(scratch, "skins"));
#if INTEGRATED_BETA
                        if (symbolSheet != null) DirectBeta.StageSymbols(scratch, symbolSheet);
#endif
                        if (direct) mount.Complete(betaWeaponHudStaged);
#if RNC_STANDALONE
                        }
#endif
                    }
                    var start = new ProcessStartInfo(Path.Combine(scratch, executable)) {
                        WorkingDirectory = scratch, UseShellExecute = false, Arguments = spawnCar == null ? "" : "-spawncar " + spawnCar
                    };
                    start.EnvironmentVariables["GTA_COLLECTION_DELIVERY"] = delivery ? "1" : "0";
#if RNC_STANDALONE
                    start.EnvironmentVariables["GTA_COLLECTION_CACHE"] = Root;
                    start.EnvironmentVariables["GTA_COLLECTION_USERFILES"] = sessionSaves;
#endif
#if RNC_STANDALONE
                    start.EnvironmentVariables["GTA_COLLECTION_CLASSIC"] = edition.IsClean ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_LINKED_BETA"] = direct || (edition.IsClean && !configure) ? "1" : "0";
#else
                    start.EnvironmentVariables["GTA_COLLECTION_LINKED_BETA"] = direct ? "1" : "0";
#endif
                    SetStoryEnvironment(start, edition, stock, configure);
                    // Resolve the voice even on an off launch so the live switch can enable it.
                    // Another ending mix may have different timing. Leave it untouched.
                    start.EnvironmentVariables.Remove("GTA_COLLECTION_CREDITS_VOICE");
                    start.EnvironmentVariables.Remove("GTA_COLLECTION_CREDITS_JOIN");
                    if (edition.IsBetaStory && !stock && !configure)
                    {
                        var credits = available.FirstOrDefault(m => m.Id == "beta-credits");
                        if (credits != null)
                        {
                            string voice = Path.Combine(Path.GetDirectoryName(credits.AssetRoot), "Maria.wav");
                            string ending = Path.Combine(scratch, @"audio\END.mp3");
                            if (File.Exists(voice) && File.Exists(ending) &&
                                Hash(voice) == "29F36C11766FD2CBDC131A88F270F9C5F2B27DED4BA697269E978844C8B9699C" &&
                                Hash(ending) == "730DBB34196265B1DBFD391F0C890321744CE98A0A27B480211F0BAF2A4914A4")
                            {
                                start.EnvironmentVariables["GTA_COLLECTION_CREDITS_VOICE"] = voice;
                                string join = Path.Combine(Path.GetDirectoryName(credits.AssetRoot), "Dollars.wav");
                                if (File.Exists(join) && Hash(join) == "367319B4DE1E9B15B50EED69C104C28A5DD1E2E4D3D0EDC5FB93556C701AB243")
                                    start.EnvironmentVariables["GTA_COLLECTION_CREDITS_JOIN"] = join;
                            }
                        }
                    }

                    start.EnvironmentVariables["GTA_COLLECTION_PIXEL"] = pixelModule != null ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_WORLD_MATERIALS"] =
                        nativeGta2000 && File.Exists(Path.Combine(scratch, "neo", "neo.txd")) &&
                        !dropIns.Any(m => m.DropInAssets.Keys.Any(k => new[] { "neo.txd", "carTweakingTable.dat",
                            "worldTweakingTable.dat", "rimTweakingTable.dat" }.Contains(Path.GetFileName(k), Paths))) ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_COMPONENTS"] = components && !configure ? "1" : "0";
#if INTEGRATED_BETA
                    // Alias only in the live menu and component lookup. INI
                    // ownership and the staged atlas use the original folder ID.
                    if (active.Contains(BetaMenuColours) && PortableBeta.Active(edition))
                        active.Add(CollectionModProfile.MenuColours);
#endif
                    start.EnvironmentVariables["GTA_COLLECTION_ACTIVE"] = components && !configure ?
                        "|" + string.Join("|", active) + "|" : "";
                    start.EnvironmentVariables["GTA_COLLECTION_LEGACY_MASKS"] = useMasks && !nativeGta2000 ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_FOREVER"] = useForever ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_NATIVE_GTA2000"] = nativeGta2000 ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_RETAIL_STORY"] = retailGta2000Story ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_FUSION_FIXES"] = enabled.Any(m => m.NativeFeature == "fusionfix-re3") ? "1" : "0";
                    var antennas = available.FirstOrDefault(m => m.NativeFeature == "rc-vehicle-antennas");
                    start.EnvironmentVariables["GTA_COLLECTION_VEHICLE_ANTENNAS"] =
                        antennas != null && active.Contains(antennas.Id) ? "1" : "0";
                    start.EnvironmentVariables.Remove("GTA_COLLECTION_ANTENNA_SETTINGS");
                    if (antennas != null)
                        start.EnvironmentVariables["GTA_COLLECTION_ANTENNA_SETTINGS"] =
                            Path.Combine(antennas.AssetRoot, @"data\rcwhip.dat");
                    start.EnvironmentVariables["GTA_COLLECTION_MANUAL_RELOAD"] = useNativeReload ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_BETA_VEGETATION"] =
                        edition.ContentPreset == "GTA III Beta" && !stock && !configure &&
                        active.Contains("beta-no-vegetation") ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_III_BETA"] = useBeta ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_BETA_WEAPON_HUD"] = betaWeaponHudStaged ? "1" : "0";
                    start.EnvironmentVariables["GTA_COLLECTION_III_ALPHA"] = useAlpha ? "1" : "0";
                    if (prepareOnly) return 0;
                    if (direct) mount.PrepareLaunch(savedLoaderConfig);
#if RNC_STANDALONE
                    DirectBeta.Loading(DirectBeta.Step.Settings);
#endif
                    string gta2000Settings = Path.Combine(profile, NativeGta2000.Settings);
                    if (nativeGta2000)
                    {
                        NativeGta2000.SaveDirectory(saves, components && !active.Contains("g2k-menu"));
                        NativeGta2000.StageSettings(scratch, gta2000Campaign, gta2000Settings, pixelModule != null, pixelSettings,
                            enabled.Any(mod => mod.NativeFolder == "valkyrie-vehicle-deformation"));
                    }
                    else PixelGfx.Stage(scratch, !configure && selected.Mods.Contains(PixelGfx.ModId), pixelSettings);
                    if (availablePixel != null)
                    {
                        if (pixelModule == null && pixelSettings != null)
                        {
                            string iniPath = Path.Combine(scratch, PixelGfx.RuntimeFile);
                            // The standalone cache persists between launches. Reset the
                            // previous on-state before arming the dormant provider.
                            var options = new List<string> { "[Graphics]", "PixelGFX=0", "" };
                            File.WriteAllLines(iniPath, PixelGfx.ApplySection(options, pixelSettings));
                        }
                        PixelGfx.StageModule(Path.GetDirectoryName(availablePixel.AssetRoot), scratch, edition.Engine == "re3");
                    }
                    StageCleanFeatures(edition, stock, editionProfile, scratch);
#if RNC_STANDALONE
                    if (useModMenu) CollectionModProfile.Stage(scratch, edition, available, selected, pendingCatalog);
#else
                    if (useModMenu) CollectionModProfile.Stage(scratch, edition, available, selected);
#endif
#if PORTABLE_BETA
                    BetaSession.Remember(scratch, profile);
#else
                    if (direct) BetaSession.Remember(scratch, profile);
#endif
#if RNC_STANDALONE
                    Directory.CreateDirectory(sessionSaves);
#else
                    if (Directory.Exists(saves)) Directory.Move(saves, sessionSaves);
#endif
                    if (direct) mount.Started = true;
                    string ini = edition.Engine + ".ini";
                    string oldIni = Path.Combine(profile, ini);
#if RNC_STANDALONE
                    if (!DirectBeta.Verify)
                        oldIni = RaceControl.SettingsFile(editionProfile, oldIni);
#endif
                    string sessionIni = Path.Combine(scratch, ini);
#if INTEGRATED_BETA
                    if (DirectBeta.Verify)
                        DirectBeta.TestSettings(sessionIni);
                    else
#endif
                    if (File.Exists(oldIni)) File.Copy(oldIni, sessionIni, true);
                    else if (edition.ContentPreset == "GTA III Beta" && !stock && !configure && !File.Exists(sessionIni))
                    {
                        // Start at re3's slider minimum. Saved settings always win on later launches.
                        var display = new List<string> { "[Display]", "DrawDistance=0.800000" };
                        if (useBeta || (edition.IsBetaStory && active.Contains("e3-orange-radar")))
                            display.Add("GPS=0");
                        File.WriteAllLines(sessionIni, display);
                    }

                    start.EnvironmentVariables.Remove("GTA_COLLECTION_MOD_MENU");
                    if (useModMenu) start.EnvironmentVariables["GTA_COLLECTION_MOD_MENU"] = scratch;
                    foreach (string key in new[] { "GTA_COLLECTION_TRAINER_MODULE", "GTA_COLLECTION_TRAINER_PROFILE", "GTA_COLLECTION_TRAINER_ON" })
                        start.EnvironmentVariables.Remove(key);
                    var trainer = available.FirstOrDefault(m => m.NativeFeature == "trainer");
                    if (useModMenu && trainer != null)
                    {
                        string folder = Path.GetDirectoryName(trainer.AssetRoot);
                        string module = Path.Combine(folder, "trainer-" + edition.Engine + ".dll");
                        if (active.Contains(TrainerId) && !File.Exists(module))
                            throw new FileNotFoundException("Missing shared Trainer module.", module);
                        string trainerProfile = modProfile;
#if INTEGRATED_BETA
                        // Trainer shutdown can save settings. Keep verification
                        // toggles confined to this session's scratch directory.
                        if (DirectBeta.Verify)
                        {
                            trainerProfile = Path.Combine(scratch, "verify-trainer");
                            Directory.CreateDirectory(trainerProfile);
                        }
#endif
                        string settings = Path.Combine(trainerProfile, "trainer.ini");
                        if (!File.Exists(settings)) File.Copy(Path.Combine(folder, "trainer.ini"), settings);
                        start.EnvironmentVariables["GTA_COLLECTION_TRAINER_MODULE"] = module;
                        start.EnvironmentVariables["GTA_COLLECTION_TRAINER_PROFILE"] = trainerProfile;
                        start.EnvironmentVariables["GTA_COLLECTION_TRAINER_ON"] = active.Contains(TrainerId) ? "1" : "0";
                    }
                    int recordingMode = !configure && RecordingMode.Active(sessionIni, edition.Engine) ?
                        RecordingMode.Prepare(sessionIni, edition.Engine) : 0;
                    int exitCode;
#if INTEGRATED_BETA
                    bool classicBaseReady = false;
                    Func<string, string> refresh = id => {
                        // Re-read the complete menu transaction, including priority
                        // edits. A failed native switch can replay the previous
                        // receipt without retaining any speculative provider state.
                        var preview = available.Select(m => m.Preview()).ToList();
                        var next = CollectionModProfile.MenuSelection(scratch, edition, preview, selected, true);
                        var members = CollectionModProfile.LiveMembers(edition, preview, selected, id);
                        var resolved = Resolve(edition, preview, next.Mods);
                        string mission = delivery ? available.Single(m => m.Id == "iii-beta-demo").AssetRoot : null;
                        string root;
                        if (DirectBeta.SimpleReader(id))
                            root = DirectBeta.ResolveFiles(scratch, id, baseProviders, resolved, edition.IsBetaStory || edition.IsClean, mission);
                        else
                        {
                            if (edition.IsClean && !direct && !classicBaseReady)
                            {
                                StageLiveLayers(scratch, edition, baseProviders, available, enabled, null, null);
                                classicBaseReady = true;
                            }
                            root = StageLiveLayers(scratch, edition, baseProviders, preview, resolved, members, mission);
                        }
                        DirectBeta.UpdateSelection(edition, resolved);
                        return root;
                    };
#if RNC_STANDALONE
                    DirectBeta.Loading(DirectBeta.Step.Scripts);
                    exitCode = DirectBeta.EnterGame(start, useModMenu && !configure ? refresh : null);
#else
                    if (direct) exitCode = DirectBeta.EnterGame(start, refresh);
                    else
#endif
#endif
#if !RNC_STANDALONE
                    using (var game = Process.Start(start))
                    {
#if PORTABLE_BETA
                        using (var presence = stock || configure ? null : PortableBeta.Presence(game.Id))
                            FocusAudio.Wait(game, Path.Combine(PortableBeta.User, "audio-" + Path.GetFileName(scratch) + ".txt"));
#else
                        FocusAudio.Wait(game, Path.Combine(Root, ".cache", "audio-" + Path.GetFileName(scratch) + ".txt"));
#endif
                        exitCode = game.ExitCode;
                    }
#endif
                    RecordingMode.Restore(sessionIni, recordingMode);
                    if (File.Exists(sessionIni))
                        ReplaceFile(sessionIni, oldIni);
                    if (exitCode != 0)
                    {
                        string rendererError = Path.Combine(scratch, "collection-renderer-error.txt");
                        if (File.Exists(rendererError))
                            throw new InvalidOperationException(File.ReadAllText(rendererError).Trim());
                        throw new InvalidOperationException(edition.Engine + " exited with code 0x" +
                            unchecked((uint)exitCode).ToString("X8") + ".");
                    }
#if INTEGRATED_BETA
                    if (DirectBeta.Verify) return 0; // Never commit menu edits or graphics settings from a test.
#endif
                    if (availablePixel != null && !configure && !stock) PixelGfx.SaveControls(scratch, pixelPath, pixelSettings);
                    if (nativeGta2000 && File.Exists(Path.Combine(scratch, NativeGta2000.Settings)))
                    {
                        string path = Path.Combine(scratch, NativeGta2000.Settings);
                        if (pixelSettings != null)
                            File.WriteAllLines(path, PixelGfx.ApplySection(File.ReadAllLines(path).ToList(), new string[0]));
                        ReplaceFile(path, gta2000Settings);
                    }
                    string loaderConfig = Path.Combine(scratch, configPath);
                    if (useModMenu && File.Exists(loaderConfig)) ReplaceFile(loaderConfig, savedLoaderConfig);
                    bool savedFromMenu = useModMenu && CollectionModProfile.Commit(scratch, edition, available);
                    if (!savedFromMenu && ((!configure && selected.HasNewDropIns) ||
                        (NativeGta2000.IsEdition(edition) && nativeGta2000 && (!File.Exists(ProfilePath(edition)) ||
                            !File.ReadLines(ProfilePath(edition)).Contains(NativeGta2000.ProfileMarker)))))
                        SaveProfile(edition, available, selected);
                    return 0;
                }
                finally
                {
                    foreach (var handle in handles) handle.Dispose();
                    // A failed save move leaves the session intact for recovery.
#if RNC_STANDALONE
                    if (direct) mount.Close();
                    else if (edition.IsClean) ClearLiveLayers(scratch);
#else
                    if ((!direct || mount.Started) && Directory.Exists(sessionSaves)) Directory.Move(sessionSaves, saves);
                    if (direct) mount.Close();
                    else Directory.Delete(scratch, true);
#endif
                }
            }
        }

        static bool RestoreFrontendText(string relative, string source, string runtime,
                                        Dictionary<string, string> modFiles, string destination)
        {
            if (!relative.StartsWith("text\\", StringComparison.OrdinalIgnoreCase) ||
                !relative.EndsWith(".gxt", StringComparison.OrdinalIgnoreCase) || !modFiles.ContainsKey(relative))
                return false;
#if PORTABLE_BETA
            string original = Path.Combine(runtime, @"modloader\.data\resources", relative);
#else
            string original = Path.Combine(runtime, relative);
#endif
            return File.Exists(original) && FrontendText.RestoreMissingLabels(source, original, destination);
        }

        // Readers may share large immutable media. Drop-in edits detach the session copy first.
        static readonly HashSet<string> MediaTypes = new HashSet<string>(
            new[] { ".img", ".dir", ".wav", ".adf", ".mp3", ".raw", ".txd" }, Paths);
        internal static class Outfits
        {
            internal static readonly string[][] Rows = ModTable("outfits").ToArray();
            internal static bool Stem(string value) { return Regex.IsMatch(value, @"\A[A-Za-z0-9_-]{1,48}\z"); }
            static bool Relative(string value)
            {
                return value.Length <= 128 && value.Split('/').All(token =>
                    Regex.IsMatch(token, @"\A[A-Za-z0-9_-][A-Za-z0-9 _-]{0,47}\z") && token == token.Trim());
            }
            internal static readonly string[] Folders = Rows.FirstOrDefault(r => r.Length == 5 && r[0] == "folders" &&
                ValidId(r[1]) && Relative(r[2]) && ValidId(r[3]) && ValidId(r[4]));
            internal static readonly string[] Player = Rows.FirstOrDefault(r => r.Length == 6 && r[0] == "player" &&
                ValidId(r[1]) && Relative(r[2]) && ValidId(r[3]) && Stem(r[4]) && Stem(r[5]));
            internal static readonly string[][] Bodies = Rows.Where(r => r.Length == 5 && r[0] == "body" &&
                Stem(r[1]) && Stem(r[2]) && Stem(r[3])).ToArray();

            internal static void Stamp(StringBuilder data, string profile, Action<StringBuilder,string> tree)
            {
                foreach (var row in Rows) data.AppendLine(String.Join("\t", row));
                if (Folders == null) return;
                tree(data, Path.Combine(profile, Folders[1]));
#if PORTABLE_BETA
                tree(data, Path.Combine(Root, "modloader", Folders[2]));
#endif
            }
        }

        static void StageOutfits(string scratch, Edition edition, List<FileStream> handles)
        {
            var folders = Outfits.Folders;
            if (folders == null) return;
            string family = Path.Combine(scratch, "modloader", folders[3], "models");
#if PORTABLE_BETA
            string local = Path.Combine(Root, "modloader", folders[2]);
#else
            string local = Path.Combine(Path.GetDirectoryName(ProfilePath(edition)), folders[1]);
#endif
            string target = Path.Combine(scratch, "collection-live", folders[4]);
            var staged = new HashSet<string>(Paths);
            foreach (var row in Outfits.Rows.Where(r => r.Length == 6 && r[0] == "outfit" && Outfits.Stem(r[3])))
            {
                var suffixes = new List<string> { "" };
                if (row[5] == "siblings") suffixes.AddRange(Outfits.Bodies.Where(r => r[3] != "-").Select(r => r[3]));
                foreach (string suffix in suffixes)
                {
                    string name = row[3] + suffix;
                    if (!staged.Add(name)) continue;
                    string texture = row[4] == "-" && suffix.Length == 0 ? ".bmp" : ".txd";
                    string stem = Path.Combine(local, name);
                    // Never mix the local model with a different provider's texture.
                    if (row[5] == "family" && (!File.Exists(stem + ".dff") || !File.Exists(stem + texture)))
                        stem = Path.Combine(family, name);
                    var pair = new[] { stem + ".dff", stem + texture };
                    if (!pair.All(File.Exists)) continue;
                    Directory.CreateDirectory(target);
                    foreach (string file in pair)
                    {
                        string dest = Path.Combine(target, Path.GetFileName(file));
                        if (!LockAndLink(file, dest, handles)) File.Copy(file, dest);
                    }
                }
            }

            string skins = Path.Combine(Path.GetDirectoryName(ProfilePath(edition)), "skins");
            var rows = new List<string>();
            var original = Outfits.Rows.FirstOrDefault(r => r.Length == 3 && r[0] == "release" &&
                ValidId(r[1]) && r[1].Length <= 28 && r[2].Length > 0 && r[2].Length <= 95);
            bool release = original != null && ArchiveReuse.ExtractReleasePlayer(Path.Combine(BasePath(edition.Engine), "models"),
                target, original[1], Outfits.Bodies);
            if (release) rows.Add(original[1] + "\t" + original[2] + "\tpair\t");
            var custom = Directory.Exists(skins) && (File.GetAttributes(skins) & FileAttributes.ReparsePoint) == 0
                ? Directory.EnumerateFiles(skins) : Enumerable.Empty<string>();
            // A stable short key fits both the 32-byte skin name and the texture cache.
            // Keep filenames out of the scratch paths and the saved selection.
            foreach (string file in custom.OrderBy(f => f, Paths))
            {
                string ext = Path.GetExtension(file).ToLowerInvariant();
                if (ext != ".bmp" && ext != ".txd") continue;
                string model = Path.ChangeExtension(file, ".dff");
                bool paired = File.Exists(model);
                if (ext == ".txd" && !paired) continue;
                if (ext == ".bmp" && paired && File.Exists(Path.ChangeExtension(file, ".txd"))) continue;
                string label = Path.GetFileNameWithoutExtension(file);
                if (release && Paths.Equals(label, original[2])) continue;
                if (!Regex.IsMatch(label, @"^[A-Za-z0-9][A-Za-z0-9 _()-]{0,30}$")) continue;
                if (Regex.IsMatch(label, @"(?:^|[ _(-])(?:prison\d*|player[px]|alpha)(?:$|[ _)-])",
                                  RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)) continue;
                var inputs = paired ? new[] { file, model } : new[] { file };
                if (inputs.Any(f => (File.GetAttributes(f) & FileAttributes.ReparsePoint) != 0 ||
                    new FileInfo(f).Length > 16 * 1024 * 1024 || new FileInfo(f).Length < 12)) continue;
                string texture = "";
                if (ext == ".txd")
                {
                    texture = DropInMods.FirstTextureName(file);
                    if (String.IsNullOrEmpty(texture) || texture.Any(c => c < ' ' || c > '~')) continue;
                }
                else
                {
                    using (var stream = File.OpenRead(file))
                        if (stream.ReadByte() != 'B' || stream.ReadByte() != 'M') continue;
                }
                string id;
                using (var hash = SHA256.Create())
                    id = "user-" + BitConverter.ToString(hash.ComputeHash(Encoding.ASCII.GetBytes(label.ToUpperInvariant())),
                        0, 10).Replace("-", "").ToLowerInvariant();
                Directory.CreateDirectory(target);
                foreach (string input in inputs)
                {
                    string dest = Path.Combine(target, id + Path.GetExtension(input).ToLowerInvariant());
                    if (!LockAndLink(input, dest, handles)) File.Copy(input, dest);
                }
                rows.Add(id + "\t" + label + "\t" + (paired ? "pair" : "stock") + "\t" + texture);
            }
            if (rows.Count != 0) File.WriteAllLines(Path.Combine(target, "skins.txt"), rows, Encoding.ASCII);
        }

        static void ReserveAppearanceAssets(string scratch, string family, string subfolder)
        {
            string folder = Path.Combine(scratch, "modloader", family, subfolder);
            string marker = Path.Combine(folder, ".val-assets");
            if (Directory.Exists(folder) && !File.Exists(marker))
                File.WriteAllText(marker, "Collection appearance assets");
        }

        static void StageAppearanceSwitches(string scratch, Edition edition, List<Mod> available, HashSet<string> active,
                                            Dictionary<string, string> mounted, List<FileStream> handles)
        {
            // These folders are read by the appearance service for player setup and scene actors.
            var families = new HashSet<string>(StringComparer.Ordinal);
            var assets = new Dictionary<string, string>(StringComparer.Ordinal);
            foreach (var row in ModTable("resources"))
            {
                if (row.Length == 2 && row[0] == "models") families.Add(row[1]);
                if (row.Length != 3 || row[0] != "media") continue;
                if (assets.ContainsKey(row[1]) || (row[2] != "*" && row[2].Split('/').Any(part =>
                    part.Length == 0 || part.StartsWith(".") || part.EndsWith(".") ||
                    part.Any(ch => !"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.".Contains(ch)))))
                    throw new InvalidDataException("Invalid media rule in resources.tsv.");
                assets.Add(row[1], row[2].Replace('/', Path.DirectorySeparatorChar));
            }
            var entries = new List<string>();
            var owners = new HashSet<string>(Paths);
            var placement = WorldParts.Placements();
            foreach (var mod in available)
            {
                string family = String.IsNullOrEmpty(mod.MountAs) ? mod.NativeFolder : mod.MountAs;
                string media;
                assets.TryGetValue(mod.Id, out media);
                if (placement != null && mod.Id == placement.Provider) media = "*";
                if (media == null && !families.Contains(family)) continue;
                string folder = Path.GetDirectoryName(mod.AssetRoot);
                if (!mod.LooseNative && String.IsNullOrEmpty(mod.MountAs)) folder = Path.Combine(folder, "native");
                string models = Path.Combine(folder, "models");
                string[] sources;
                if (media == "*")
                {
                    sources = Directory.GetFiles(folder, "*", SearchOption.AllDirectories)
                        .Where(f => !Path.GetFileName(f).StartsWith(".") && NativeModAsset(f.Substring(folder.Length + 1))).ToArray();
                    // A mixed-owner set cannot safely unload a whole service.
                    if (sources.Any(f => {
                        string winner, key = NativeAssetPath(family, f.Substring(folder.Length + 1));
                        return owners.Contains(key) || (mounted.TryGetValue(key, out winner) && !Paths.Equals(f, winner));
                    })) continue;
                }
                else if (media != null)
                {
                    string asset = Path.Combine(folder, media);
                    if (!File.Exists(asset)) asset = Path.Combine(folder, NativeAssetKey(family, media));
                    if (!File.Exists(asset)) continue;
                    sources = new[] { asset };
                }
                else if (Directory.Exists(models)) sources = Directory.GetFiles(models, "*", SearchOption.AllDirectories);
                else continue;
                foreach (string source in sources)
                {
                    string relative = NativeAssetPath(family, source.Substring(folder.Length + 1));
                    string owner;
                    if ((mounted.TryGetValue(relative, out owner) && !Paths.Equals(source, owner)) || !owners.Add(relative))
                        continue;
                    string target = Path.Combine(scratch, relative);
                    if (!File.Exists(target))
                    {
                        Directory.CreateDirectory(Path.GetDirectoryName(target));
                        if (!LockAndLink(source, target, handles)) File.Copy(source, target);
                    }
                    entries.Add(mod.Id + "\t" + (active.Contains(mod.Id) ? "1" : "0") + "\t" + relative);
                }
            }
            // Staged preview assets should not replace the active scene actors.
            foreach (var r in Outfits.Rows)
                if (r.Length == 5 && r[0] == "reserve" && (r[1] == "*" || r[1] == edition.Name) &&
                    ValidId(r[2]) && (r[3] == "models" || r[3] == "anim") &&
                    (r[4] == "*" || (ValidId(r[4]) && !active.Contains(r[4]))))
                    ReserveAppearanceAssets(scratch, r[2], r[3]);
            File.WriteAllLines(Path.Combine(scratch, "collection-appearance.txt"), entries);
        }

        static bool SkinBitmap(string relative)
        {
            return Paths.Equals(relative, @"models\generic\player.bmp") ||
                (Paths.Equals(Path.GetDirectoryName(relative), "skins") && Paths.Equals(Path.GetExtension(relative), ".bmp"));
        }

        static void StageSkinBitmaps(string root, List<Mod> available, HashSet<string> active,
            Dictionary<string,string> originals, Dictionary<string,string> overlays, List<Mod> dropIns, List<FileStream> handles)
        {
            var rows = new List<string>();
            var packs = available.Where(m => m.Id == "forever-skins" || m.Id == "vc-beta-skins").ToList();
            var claims = new HashSet<string>(Paths);
            foreach (var mod in packs)
            {
                if (!Directory.Exists(mod.AssetRoot)) continue;
                foreach (string source in Directory.GetFiles(mod.AssetRoot, "*.bmp", SearchOption.AllDirectories))
                {
                    string key = source.Substring(mod.AssetRoot.Length + 1), winner;
                    if (!SkinBitmap(key) || dropIns.Any(m => m.DropInAssets.Keys.Any(k => Paths.Equals(Path.GetFileName(k), Path.GetFileName(key))))) continue;
                    if (overlays.TryGetValue(key, out winner) && !packs.Any(m => Under(winner, m.AssetRoot))) continue;
                    if (claims.Add(key))
                    {
                        string original;
                        if (originals.TryGetValue(key, out original))
                        {
                            string dest = Path.Combine(root, "collection-live", "base-skins", key);
                            Directory.CreateDirectory(Path.GetDirectoryName(dest));
                            if (!LockAndLink(original, dest, handles)) File.Copy(original, dest);
                        }
                    }
                    string variant = Path.Combine(root, "collection-live", mod.Id, key);
                    Directory.CreateDirectory(Path.GetDirectoryName(variant));
                    if (!LockAndLink(source, variant, handles)) File.Copy(source, variant);
                    string listed = Path.Combine(root, key);
                    if (!File.Exists(listed))
                    {
                        Directory.CreateDirectory(Path.GetDirectoryName(listed));
                        if (!LockAndLink(source, listed, handles)) File.Copy(source, listed);
                    }
                    rows.Add(mod.Id + "\t" + (active.Contains(mod.Id) ? "1" : "0") + "\t" + key);
                }
            }
            File.WriteAllLines(Path.Combine(root, "collection-skins.txt"), rows);
        }

        // A COL1 file may contain the same named collisions in a different order.
        static Dictionary<string,byte[]> CollisionRecords(string file)
        {
            var models=new Dictionary<string,byte[]>(Paths);
            using(var reader=new BinaryReader(File.OpenRead(file))){
                while(reader.BaseStream.Position<reader.BaseStream.Length){
                    if(reader.BaseStream.Length-reader.BaseStream.Position<32 || reader.ReadUInt32()!=0x4c4c4f43)return null;
                    int size=reader.ReadInt32();
                    if(size<24 || size>reader.BaseStream.Length-reader.BaseStream.Position)return null;
                    var field=reader.ReadBytes(24);
                    int end=Array.IndexOf(field,(byte)0);
                    if(end<0)return null;
                    string name=System.Text.Encoding.ASCII.GetString(field,0,end);
                    if(name.Length==0 || models.ContainsKey(name))return null;
                    models.Add(name,reader.ReadBytes(size-24));
                }
            }
            return models;
        }
        static void StageGenericModelPacks(string root,List<Mod> available,Dictionary<string,string> originals,
            Dictionary<string,string> overlays,List<Mod> dropIns,List<FileStream> handles)
        {
            foreach(var mod in available.Where(m=>m.Id=="alpha-weapons" || m.Id=="vc-beta-wheels")){
                bool wheels=mod.Id=="vc-beta-wheels";
                var keys=wheels ? new[]{@"models\generic\wheels.dff",@"models\generic\wheels.txd",@"data\carcols.dat"} :
                                  new[]{@"models\generic\weapons.dff",@"models\coll\weapons.col",@"data\weapon.dat"};
                if(keys.Any(key=>!originals.ContainsKey(key) || !File.Exists(Path.Combine(mod.AssetRoot,key)) ||
                   (overlays.ContainsKey(key) && !Paths.Equals(overlays[key],Path.Combine(mod.AssetRoot,key))) ||
                   dropIns.Any(m=>m.DropInAssets.Keys.Any(k=>Paths.Equals(Path.GetFileName(k),Path.GetFileName(key))))))continue;
                if(!wheels){
                    var a=CollisionRecords(originals[keys[1]]);var b=CollisionRecords(Path.Combine(mod.AssetRoot,keys[1]));
                    if(a==null || b==null || a.Count!=b.Count || a.Any(k=>!b.ContainsKey(k.Key)||!b[k.Key].SequenceEqual(k.Value)))continue;
                }
                foreach(bool on in new[]{false,true}){
                    string dir=Path.Combine(root,"collection-live",mod.Id,on?"on":"off");
                    Directory.CreateDirectory(dir);
                    foreach(var key in keys){
                        string source=on?Path.Combine(mod.AssetRoot,key):originals[key], target=Path.Combine(dir,Path.GetFileName(key));
                        if(!LockAndLink(source,target,handles))File.Copy(source,target);
                    }
                }
            }
        }

        static void StageBetaPlayer(string root, Mod actor, Dictionary<string,string> overlays, List<Mod> dropIns,
                                    bool inPlace = false)
        {
            const string dat = @"data\default.dat";
            var rule = Outfits.Player;
            if (rule == null || actor.Id != rule[1]) return;
            string image = Path.Combine("models", rule[2].Replace('/', '\\') + ".img");
            string source = Path.Combine(actor.AssetRoot,image), index = Path.ChangeExtension(source,".dir");
            if (!File.Exists(source) || !File.Exists(index)) return;
            foreach(string key in new[]{dat,image,Path.ChangeExtension(image,".dir")}){
                string winner;
                if(overlays.TryGetValue(key,out winner) && !Paths.Equals(winner,Path.Combine(actor.AssetRoot,key)))return;
            }
            var pair = new[] { rule[4]+".dff", rule[4]+".txd" };
            var reserved = new HashSet<string>(pair, Paths) { Path.GetFileName(dat), Path.GetFileName(image), Path.GetFileName(index) };
            if(dropIns.Any(m => m.DropInAssets.Keys.Any(k => reserved.Contains(Path.GetFileName(k)))))return;
            if(!ArchiveReuse.MemberNames(source).SetEquals(pair))return;
            string directory=Path.Combine(root,"collection-live",rule[3]);
            Directory.CreateDirectory(directory);
            if (inPlace)
            {
                BetaSession.CheckTree(directory);
                foreach(var file in pair) File.Delete(Path.Combine(directory,file));
            }
            ArchiveReuse.ExtractActor(source,directory,rule[4],rule[4]);
            string real=Path.Combine(Path.GetDirectoryName(actor.AssetRoot),"assets",rule[5]);
            if(Directory.Exists(real)){
                string target=Path.Combine(directory,rule[5]);
                Directory.CreateDirectory(target);
                foreach(string model in Outfits.Bodies.Select(r => r[2]).Distinct(Paths))
                    foreach(string suffix in new[]{".dff",".txd"})
                        ReplaceFile(Path.Combine(real,model+suffix),Path.Combine(target,model+suffix),sessionOnly:true);
            }
            if (inPlace) return;
            string level=Path.Combine(root,dat);
            var encoding=System.Text.Encoding.GetEncoding(28591);
            var lines=File.ReadAllLines(level,encoding);
            var retained=lines.Where(l=>!Paths.Equals(l.Trim(),"CDIMAGE " + image)).ToArray();
            if(retained.Length!=lines.Length){
                File.Delete(level);
                File.WriteAllLines(level,retained,encoding);
            }
        }

        static bool IsAlphaModelPack(Mod mod) { return mod.Id == "alpha-cars" || mod.Id == "alpha-pedestrians"; }

        static HashSet<string> StageAlphaModels(string root, List<Mod> available, HashSet<string> active,
                                               List<Mod> overlays, List<FileStream> handles)
        {
            var installed = new HashSet<string>();
            string image = Path.Combine(root, @"models\gta3.img");
            if (!File.Exists(Path.ChangeExtension(image, ".dir"))) return installed;
            var stock = ArchiveReuse.MemberNames(image);
            var rows = new List<string>();
            foreach (var mod in available.Where(IsAlphaModelPack))
            {
                if (mod.DropInAssets == null || mod.DropInAssets.Count == 0) continue;
                var members = mod.DropInAssets.Keys.Select(k => Path.GetFileName(k)).ToList();
                if (members.Any(n => !stock.Contains(n) || !(Paths.Equals(Path.GetExtension(n), ".dff") || Paths.Equals(Path.GetExtension(n), ".txd"))) ||
                    members.Distinct(Paths).Count() != members.Count ||
                    overlays.Any(m => m.Id != mod.Id && m.DropInAssets.Keys.Any(k => members.Contains(Path.GetFileName(k), Paths)))) continue;
                string dir = Path.Combine(root, "collection-live", mod.Id);
                Directory.CreateDirectory(dir);
                foreach (var file in mod.DropInAssets)
                {
                    string name = Path.GetFileName(file.Key), target = Path.Combine(dir, name);
                    if (!LockAndLink(file.Value, target, handles)) File.Copy(file.Value, target);
                    rows.Add(mod.Id + "\t" + (active.Contains(mod.Id) ? "1" : "0") + "\t" + name);
                }
                installed.Add(mod.Id);
            }
            File.WriteAllLines(Path.Combine(root, "collection-streams.txt"), rows);
            return installed;
        }

        // Keep the selected set in TXD for the normal loader. Only stage its
        // opposite, and never bypass an unrelated mod's loading screen.
        static void StageStoryLoading(string root, string baseline, Mod blue, bool active,
                                      Dictionary<string, Mod> owners, List<Mod> dropIns, List<FileStream> handles)
        {
            if (blue == null || dropIns.SelectMany(m => m.DropInAssets.Keys).Any(key =>
                    Path.GetFileName(key).StartsWith("loadsc", StringComparison.OrdinalIgnoreCase))) return;
            var slots = Enumerable.Range(1, 25).Where(i => i != 24).Select(i => @"txd\loadsc" + i + ".txd").ToArray();
            if (ResourceBindings.Owner("loading").Length == 0) return;
            string dir = Path.Combine(root, "collection-live", ResourceBindings.Owner("loading"), active ? "off" : "on");
#if PORTABLE_BETA
            // Portable editions generate the pictures from the player's files.
            if (!active)
            {
                if (!File.Exists(Path.Combine(blue.AssetRoot, "blue.bin")) ||
                    slots.Any(key => !File.Exists(Path.Combine(baseline, key)))) return;
                try
                {
                    var alternate = new StoryLoading(blue.AssetRoot, baseline);
                    Directory.CreateDirectory(dir);
                    foreach (string key in slots)
                        alternate.Write(key, Path.Combine(dir, Path.GetFileName(key)), blue, owners);
                }
                catch (InvalidDataException)
                {
                    // A custom import may not support conversion. Keep its stock
                    // launch usable. Native only accepts a complete staged set.
                }
                return;
            }
#endif
            // The linked desktop Collection already ships the blue TXDs.
            string source = active ? baseline : blue.AssetRoot;
            var files = slots.Select(key => new FileInfo(Path.Combine(source, key))).ToList();
            if (files.Any(f => !f.Exists || f.Length != (active ? 263336 : 1048744))) return;
            Directory.CreateDirectory(dir);
            foreach (var file in files)
                LinkOrCopy(file.FullName, Path.Combine(dir, file.Name), handles);
        }

        // ChangeLinked restores the previously selected members, defaulting to
        // all available interface parts only when no choice has been saved.
        static List<Mod> BetaInterfaceParts(Edition edition, List<Mod> available, List<Mod> enabled)
        {
            var parts = available.Where(ResourceBindings.InterfacePart).ToList();
            var selected = parts.Where(enabled.Contains).ToList();
            if (selected.Count != 0 || parts.Count == 0) return selected;
            var paused = PortableBeta.PausedParts(edition);
            selected = parts.Where(m => paused.Contains(m.Id)).ToList();
            return selected.Count == 0 ? parts : selected;
        }

        static void StageBetaInterface(string scratch, List<Mod> parts, List<Mod> enabled, List<FileStream> handles)
        {
            string original = Path.Combine(scratch, @"models\hud.txd");
            string fonts = Path.Combine(scratch, @"models\fonts.txd");
            bool pager = parts.Any(m => m.Id == ResourceBindings.Owner("pager"));
            var portraits = parts.FirstOrDefault(m => m.Id == ResourceBindings.Owner("portraits"));
            var weapons = parts.FirstOrDefault(m => m.Id == ResourceBindings.Owner("icons"));
            if (!File.Exists(original) || (pager && !File.Exists(fonts))) return;
            if (ResourceBindings.Owner("interface").Length == 0) return;
            string root = Path.Combine(scratch, "collection-live", ResourceBindings.Owner("interface"));
            foreach (bool on in new[] { false, true })
            {
                string stage = Path.Combine(root, on ? "on" : "off");
                string models = Path.Combine(stage, "models");
                Directory.CreateDirectory(models);
                string hud = Path.Combine(models, "hud.txd");
                if (on && portraits != null)
                    BetaWeaponIcons.Merge(original, Path.Combine(portraits.AssetRoot, @"models\e3-mission-portraits.txd"), hud, allowDarkel: true);
                else LinkOrCopy(original, hud, handles);
                if (pager) LinkOrCopy(fonts, Path.Combine(models, "fonts.txd"), handles);
                // Always retain Marty, even when the interface pack is disabled.
                var jobs = enabled.Where(m => m.Id == "beta-marty");
                if (on && pager) jobs = jobs.Concat(parts.Where(m => m.Id == "beta-pager"));
                BetaJobs.StageHud(stage, jobs);
                if (on && weapons != null)
                {
                    string icons = Path.Combine(weapons.AssetRoot, @"collection-live\e3-weapon-icons\icons.txd");
                    BetaWeaponIcons.Merge(hud, icons, hud + ".tmp");
                    MoveToSession(hud + ".tmp", hud);
                }
            }
            File.WriteAllText(Path.Combine(root, "parts"), (weapons != null ? "1" : "0") + (pager ? "1" : "0"));
        }

#if RNC_STANDALONE
        static IDisposable BeginMount(string scratch, string editionProfile, bool direct, List<Mod> available, out BetaMount mount)
        {
            mount = direct ? new BetaMount(scratch, editionProfile) : null;
            return direct ? mount.BeginInventory(available) : null;
        }

        internal static bool MatchesStagedFile(string source, string destination)
        {
            // Staged modules are executable. A matching timestamp and length
            // alone must never let a modified copy survive a warm start.
            var target = new FileInfo(destination);
            return target.Exists && target.Length == new FileInfo(source).Length &&
                FirstLaunch.Hash(source) == FirstLaunch.Hash(destination);
        }

        internal static void StageClassicPlugins(string scratch, Dictionary<string,string> files)
        {
            var plugins = files.Where(f => f.Key.StartsWith(@"modloader\.data\plugins\", StringComparison.OrdinalIgnoreCase));
            var options = new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = 4 };
            try
            {
                System.Threading.Tasks.Parallel.ForEach(plugins, options, item => {
                    var target = BetaAssets.CheckedPath(scratch, item.Key.Replace('\\', '/'));
                    if (MatchesStagedFile(item.Value, target)) return;
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    ReplaceFile(item.Value, target);
                });
            }
            catch (AggregateException error) { throw error.Flatten().InnerExceptions[0]; }
        }

        internal static bool ClassicNeedsMount(IEnumerable<Mod> enabled)
        {
            return enabled.Any(m => m.DropInAssets != null || Directory.Exists(m.AssetRoot));
        }

        internal static void StageClassicSwitches(string scratch, Edition edition, List<Mod> available,
            HashSet<string> active, Dictionary<string,string> files, List<FileStream> handles,
            Dictionary<string,string[]> liveFiles)
        {
            // In-place Classic skips the Beta mount. Keep dormant providers
            // accessible to the same switch readers without activating them.
            BetaAssets.CheckedPath(scratch, "collection-appearance.txt");
            BetaAssets.CheckedPath(scratch, "modloader/valkyrie-buskers");
            StageAppearanceSwitches(scratch, edition, available.Where(m => m.Id == "valkyrie-buskers").ToList(),
                                    active, files, handles);
            string[] pager;
            if (liveFiles.TryGetValue("beta-pager-help", out pager))
            {
                string path = BetaAssets.CheckedPath(scratch, "collection-live/beta-pager-help/on");
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                if (!MatchesStagedFile(pager[1], path)) ReplaceFile(pager[1], path, sessionOnly:true);
            }
            var actor = available.FirstOrDefault(m => Outfits.Player != null && m.Id == Outfits.Player[1]);
            if (actor != null)
            {
                BetaAssets.CheckedPath(scratch, "collection-live/" + Outfits.Player[3]);
                StageBetaPlayer(scratch, actor, new Dictionary<string,string>(Paths), new List<Mod>(), true);
            }
        }
#endif

        static void StageInPlaceLoader(string scratch, List<Mod> enabled, bool pixelAvailable)
        {
            string library = Path.Combine(scratch, "modloader");
            Directory.CreateDirectory(library);
            // SetDir chdirs into these folders. Empty placeholders keep the
            // original relative opens working so DataPath can supply the files.
            foreach (string folder in new[] { "anim", "audio", "data", "models", "movies", "mp3", "skins", "text", "txd" })
                Directory.CreateDirectory(Path.Combine(scratch, folder));
            var include = new HashSet<string>(Paths);
            // Load the provider in standby so Classic can toggle it at runtime.
            // Re3PixelHostInit suspends rendering until the player enables it.
            if (pixelAvailable) include.Add("valkyrie-pixelgfx");
            foreach (Mod mod in enabled)
            {
                if (!mod.RootFolder || mod.Id == PixelGfx.ModId) continue;
                if (string.IsNullOrEmpty(mod.AssetRoot) || !Directory.Exists(mod.AssetRoot)) continue;
                string folder = mod.AssetRoot;
                if (Paths.Equals(Path.GetFileName(folder), "files"))
                    folder = Path.GetDirectoryName(folder);
                if (string.IsNullOrEmpty(folder) || !Under(folder, library)) continue;
                string relative = folder.Substring(library.TrimEnd('\\').Length).TrimStart('\\');
                if (relative.Length == 0) continue;
                if (relative.IndexOf('\\') < 0) include.Add(relative);
            }
            var lines = new List<string> {
                "[Folder.Config]",
                "Profile=Default",
                "[Profiles.Default.Config]",
                "IgnoreAllMods=" + (include.Count == 0 ? "true" : "false"),
                "ExcludeAllMods=true",
                "[Profiles.Default.IncludeMods]"
            };
            lines.AddRange(include);
#if RNC_STANDALONE
            string path = BetaAssets.CheckedPath(scratch, "modloader/modloader.ini");
            string config = String.Join(Environment.NewLine, lines) + Environment.NewLine;
            if (File.Exists(path) && File.ReadAllBytes(path).SequenceEqual(Encoding.UTF8.GetBytes(config))) return;
#endif
            File.WriteAllLines(Path.Combine(library, "modloader.ini"), lines, new UTF8Encoding(false));
        }

        static bool SharedMedia(string relative) { return BaseFile(relative) && MediaTypes.Contains(Path.GetExtension(relative)); }

        internal static void LinkOrCopy(string source, string destination, ICollection<FileStream> locks)
        {
            if (!LockAndLink(source, destination, locks)) File.Copy(source, destination);
        }

        static bool LockAndLink(string source, string destination, ICollection<FileStream> locks)
        {
            var handle = File.Open(source, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
            if (CreateHardLink(destination, source, IntPtr.Zero))
            {
                locks.Add(handle);
                return true;
            }
            int error = Marshal.GetLastWin32Error();
            handle.Dispose();
            // Volumes without hardlinks still use the same local setup and profile rules.
            if (error == 1 || error == 17 || error == 50) return false;
            throw new Win32Exception(error, "Unable to link the installed base asset " + destination);
        }

        internal static void ValidateImagePairs(Mod mod, Dictionary<string, string> files)
        {
            foreach (string name in files.Keys)
            {
                string extension = Path.GetExtension(name);
                if ((extension.Equals(".img", StringComparison.OrdinalIgnoreCase) &&
                     !files.ContainsKey(Path.ChangeExtension(name, ".dir"))) ||
                    (extension.Equals(".dir", StringComparison.OrdinalIgnoreCase) &&
                     !files.ContainsKey(Path.ChangeExtension(name, ".img"))))
                    throw new InvalidDataException(mod.Name + " must keep the standard IMG and DIR together: " + name);
            }
        }

        static void UseEmbeddedInfernusWheels(string scratch)
        {
            string path = Path.Combine(scratch, @"data\default.ide");
            var encoding = Encoding.GetEncoding(28591);
            string original = File.ReadAllText(path, encoding);
            // The final staged IDE may also contain another mod's Cabbie wheel setting.
            var slot = new Regex(@"(?im)^([ \t]*101[ \t]*,[ \t]*infernus[ \t]*,[^\r\n,]+(?:,[^\r\n,]+){7},[ \t]*)-?\d+(?=[ \t]*,)");
            if (slot.Matches(original).Count != 1)
                throw new InvalidDataException("Red Tall-wing Dyablo needs the Infernus vehicle definition (101).");
            File.WriteAllText(path + ".dyablo", slot.Replace(original, "${1}89"), encoding);
            File.Replace(path + ".dyablo", path, null);
        }

        // Only for the private session before engine launch. A failed stage is
        // discarded, so avoid the flush cost of File.Replace for every asset.
        // Unlink first: overwriting would modify any hard-linked original.
        internal static void MoveToSession(string prepared, string destination)
        {
            File.Delete(destination);
            File.Move(prepared, destination);
        }

        internal static void ReplaceFile(string source, string destination, bool sessionOnly = false)
        {
            string temporary = destination + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                File.Copy(source, temporary);
                if (sessionOnly) MoveToSession(temporary, destination);
                else if (File.Exists(destination)) File.Replace(temporary, destination, null);
                else File.Move(temporary, destination);
            }
            finally { if (File.Exists(temporary)) File.Delete(temporary); }
        }
    }
}
