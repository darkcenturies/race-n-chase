// Native game entry and optional live resource callback for a prepared session.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace GtaCollection
{
    public static partial class Collection
    {
        // Classic exposes individual folders as well as packs. Inspect the
        // changed providers even when turning them off, so the same consumers
        // reload the previous winner in either direction.
        static HashSet<string> LiveReaders(IEnumerable<Mod> changed)
        {
            var readers = new HashSet<string>();
            foreach (var mod in changed)
            {
                switch (mod.Id)
                {
                    case "beta-gang-sprint": readers.Add("animations"); break;
                    case "beta-marty": readers.Add("script"); readers.Add("interface"); break;
                    case "beta-pager": case "e3-mission-portraits": case "e3-weapon-icons":
                        readers.Add("interface"); break;
                    case "e3-gray-radar-rim": readers.Add("radar"); break;
                    case "e3-loading-hold": case "e3-logo": case "e3-startup": readers.Add("loading"); break;
                    case "beta-joey": case "beta-keep-outfit": readers.Add("cast"); break;
                }
                IEnumerable<string> names;
                if (mod.DropInAssets != null) names = mod.DropInAssets.Keys;
                else
                {
                    var assets = new Dictionary<string, string>(Paths);
                    AddTree(assets, mod.AssetRoot, mod.AssetRoot, AssetFile);
                    names = assets.Keys;
                }
                foreach (string key in names)
                {
                    string name = Path.GetFileName(key).ToLowerInvariant();
                    switch (name)
                    {
                        case "default.ide": case "vehicles.col": case "wheels.dff": readers.Add("vehicles"); break;
                        case "weapons.dff": readers.Add("weapons"); break;
                        case "handling.cfg": readers.Add("handling"); break;
                        case "particle.txd": readers.Add("particles"); break;
                        case "menu.txd": readers.Add("menu"); break;
                        case "hud.txd": case "fonts.txd": readers.Add("interface"); break;
                        case "timecyc.dat": readers.Add("weather"); break;
                        case "water.dat": case "waterpro.dat": case "particle.cfg": readers.Add("world"); break;
                        case "ped.ifp": readers.Add("animations"); break;
                        case "sfx.sdt": case "sfx.raw": readers.Add("sounds"); break;
                        case "head.wav": case "lips.wav": case "police.wav":
                        case "a3_ss.wav": case "c1_tex.mp3": readers.Add("audio"); break;
                        case "main.scm": readers.Add("script"); break;
                        default:
                            if (name.StartsWith("radar") && name.EndsWith(".txd")) readers.Add("radar");
                            if (name.StartsWith("loadsc") && name.EndsWith(".txd")) readers.Add("loading");
                            if (name.EndsWith(".ipl") || name.EndsWith(".ide") ||
                                (name.EndsWith(".col") && key.IndexOf(@"maps\", StringComparison.OrdinalIgnoreCase) >= 0))
                                readers.Add("city");
                            else if (name.EndsWith(".col")) readers.Add("vehicles");
                            break;
                    }
                }
            }
            return readers;
        }

        static bool LayerFile(string path)
        {
            if (!AssetFile(path)) return false;
            string key = path.ToLowerInvariant();
            if (key.StartsWith(@"data\") || key.StartsWith(@"text\") || key.StartsWith(@"models\") ||
                key.StartsWith(@"txd\loadsc")) return true;
            switch (key)
            {
                case @"anim\ped.ifp": case @"audio\sfx.sdt": case @"audio\sfx.raw":
                case @"audio\head.wav": case @"audio\lips.wav": case @"audio\police.wav":
                case @"audio\a3_ss.wav": case @"audio\c1_tex.mp3": return true;
                default: return false;
            }
        }

        static void RemoveLiveLayer(string root)
        {
            if (!Directory.Exists(root)) return;
            BetaSession.CheckTree(root);
            string marker = Path.Combine(root, ".live-layer");
            if (!File.Exists(marker) || File.ReadAllText(marker) != "1")
                throw new IOException("Unrecognized live resource folder: " + root);
            Directory.Delete(root, true);
        }

        internal static void ClearLiveLayers(string session)
        {
            string live = Path.Combine(session, "collection-live");
            if (!Directory.Exists(live)) return;
            if ((File.GetAttributes(live) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Linked live data directory.");
            foreach (string name in new[] { "classic-base", "layers" })
                foreach (string suffix in new[] { "", ".new", ".previous" })
                    RemoveLiveLayer(Path.Combine(live, name + suffix));
        }

        // Build only the data the in-process readers consume. Never call
        // StartGame, stage executables, touch saves or rewrite the launch IMG.
        // Keep the published path stable for delayed streaming on New Game.
        internal static string StageLiveLayers(string session, Edition edition, Dictionary<string, string> originals,
                                               List<Mod> available, List<Mod> enabled, string[] members, string delivery)
        {
            string live = Path.Combine(session, "collection-live");
            foreach (string dir in new[] { session, live })
                if (Directory.Exists(dir) && (File.GetAttributes(dir) & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("Linked live data directory.");
            string target = Path.Combine(live, members == null ? "classic-base" : "layers");
            string root = target + ".new", previous = target + ".previous";
            RemoveLiveLayer(root);
            RemoveLiveLayer(previous);
            var mount = new BetaMount(root);
            File.WriteAllText(Path.Combine(root, ".live-layer"), "1");
            var handles = new List<FileStream>();
            try
            {
                var active = new HashSet<string>(enabled.Select(m => m.Id));
                var readers = LiveReaders(available.Where(m => members != null && members.Contains(m.Id)));
                var files = new Dictionary<string, string>(originals, Paths);
                var owners = new Dictionary<string, Mod>(Paths);
                foreach (Mod mod in ModPriorities.Ordered(enabled.Where(m => m.DropInAssets == null && m.Id != "e3-fonts")))
                {
                    var overlay = new Dictionary<string, string>(Paths);
                    AddTree(overlay, mod.AssetRoot, mod.AssetRoot, LayerFile);
                    ValidateImagePairs(mod, overlay);
                    foreach (var file in overlay)
                    {
                        files[file.Key] = file.Value;
                        owners[file.Key] = mod;
                    }
                }
                foreach (var file in files.Where(p => LayerFile(p.Key)))
                {
                    string output = Path.Combine(root, file.Key);
                    Directory.CreateDirectory(Path.GetDirectoryName(output));
                    string original;
                    if (file.Key.StartsWith(@"text\", StringComparison.OrdinalIgnoreCase) &&
                        owners.ContainsKey(file.Key) && originals.TryGetValue(file.Key, out original) &&
                        FrontendText.RestoreMissingLabels(file.Value, original, output)) continue;
                    LinkOrCopy(file.Value, output, handles);
                }
                var loose = enabled.Where(m => m.DropInAssets != null).ToList();
                if (active.Contains("e3-red-dyablo"))
                    loose.RemoveAll(m => m.Id == "loose-vehicle-8cb4826603cf7797e970");
                if (active.Contains("beta-joey"))
                    BetaJobs.StageJoey(root, enabled.Single(m => m.Id == "beta-joey"), loose);
                var detached = new HashSet<string>(Paths);
                foreach (var group in ModPriorities.Ordered(loose).GroupBy(m => m.Priority))
                    DropInMods.Apply(root, edition, false, false, files.Keys, group.ToList(), owners, detached, mount, handles);
                mount.PublishSources();
                if (active.Contains("e3-red-dyablo")) UseEmbeddedInfernusWheels(root);

                if (members != null)
                {
                    if (edition.IsBetaStory || (edition.IsClean && !active.Contains("iii-beta-demo")))
                    {
                        BetaJobs.StageScript(root, enabled);
                        if (delivery != null) BetaJobs.StageDelivery(root, delivery);
                    }
                    var parts = edition.IsClean ? enabled.Where(m => m.Id == "beta-pager" || m.Id == "e3-weapon-icons" ||
                        m.Id == "e3-mission-portraits").ToList() : BetaInterfaceParts(edition, available, enabled);
                    StageBetaInterface(root, parts, enabled, handles);
                    string mode = parts.Any(enabled.Contains) ? "on" : "off";
                    foreach (string name in new[] { "hud.txd", "fonts.txd" })
                    {
                        string winner = Path.Combine(root, @"collection-live\pack-beta-interface", mode, "models", name);
                        if (File.Exists(winner)) ReplaceFile(winner, Path.Combine(root, "models", name), sessionOnly: true);
                    }
                    string appearance = Path.Combine(session, "collection-appearance.txt");
                    var rows = File.Exists(appearance) ? File.ReadAllLines(appearance) : new string[0];
                    File.WriteAllLines(Path.Combine(root, "collection-appearance.txt"), rows.Select(row => {
                        string[] fields = row.Split('\t');
                        if (fields.Length >= 3) fields[1] = active.Contains(fields[0]) ? "1" : "0";
                        return String.Join("\t", fields);
                    }));
                    File.WriteAllLines(Path.Combine(root, "collection-readers.txt"), readers);
                }
                // A composed TXD can itself be the source of a hard link.
                // Windows refuses to rename a directory containing open files.
                foreach (var file in handles) file.Dispose();
                handles.Clear();
                if (Directory.Exists(target))
                {
                    BetaSession.CheckTree(target);
                    if (!File.Exists(Path.Combine(target, ".live-layer")))
                        throw new IOException("Unrecognized live resource folder: " + target);
                    Directory.Move(target, previous);
                }
                try { Directory.Move(root, target); }
                catch { if (Directory.Exists(previous)) Directory.Move(previous, target); throw; }
                RemoveLiveLayer(previous);
                return target;
            }
            finally
            {
                foreach (var file in handles) file.Dispose();
                RemoveLiveLayer(root);
            }
        }
    }

    internal static class DirectBeta
    {
        internal static bool Verify;

#if RNC_STANDALONE
        delegate int WindowCommand(int action);
        static WindowCommand window;
        static int lastPump;
        // Keep this order in sync with mods/open_beta/StartupProgress.inc.
        internal enum Step { Original, Library, Assets, Profile, Mods, Settings, Scripts, Graphics }
        static int lastStatus = -1;

        internal static void StartupWindow(int action)
        {
            if (window == null) window = (WindowCommand)HostExport("CollectionStartupWindow", typeof(WindowCommand));
            if (window(action) != 0) throw new OperationCanceledException("Game startup was cancelled.");
            if (action == 3) { window = null; lastStatus = -1; }
        }

        // Only the profile STA sends window commands. Measurements count
        // completed items within a step, never wall time or remaining seconds.
        internal static void Loading(Step step, int done = 0, int count = 0)
        {
            if (window == null) return;
            int fraction = count > 0 ? (int)Math.Min(999L, 1000L * done / count) : 0;
            int status = (int)step * 1000 + fraction;
            int now = Environment.TickCount;
            if (status <= lastStatus || (lastStatus >= 0 && lastStatus / 1000 == (int)step &&
                unchecked((uint)(now - lastPump)) < 50))
            {
                PumpStartup();
                return;
            }
            lastPump = now;
            lastStatus = status;
            StartupWindow(10000 + status);
        }

        internal static void PumpStartup()
        {
            int now = Environment.TickCount;
            if (window == null || unchecked((uint)(now - lastPump)) < 100) return;
            lastPump = now;
            StartupWindow(2);
        }
#endif

        // Only called for the hash-checked 2048 x 2048 PAL8 heading.
        // Remove interior wear and retain the original silhouette of each icon.
        internal static void StageSymbols(string scratch, string sheet)
        {
            byte[] data = File.ReadAllBytes(sheet);
            const int palette = 140, pixels = palette + 256 * 4 + 4;
            string folder = Path.Combine(scratch, @"collection-live\e3-fonts");
            Directory.CreateDirectory(folder);
            using (var file = File.Create(Path.Combine(folder, "symbols.bin")))
                foreach (char c in new[] { '{', '[' })
                {
                    int left = (c - 32) % 16 * 128, top = (c - 32) / 16 * 160;
                    for (int y = 0; y < 160; ++y)
                        for (int x = 0; x < 128; ++x)
                        {
                            int index = data[pixels + (top + y) * 2048 + left + x];
                            file.WriteByte(data[palette + 4 * index + 3] >= 121 ? (byte)255 : (byte)0);
                        }
                }
        }

        internal static void TestSettings(string file)
        {
            File.WriteAllLines(file, new[] {
                "[Display]", "GPS=0",
#if !RNC_STANDALONE
                "DrawDistance=0.800000",
#endif
                "[VideoMode]",
                "Windowed=1", "Width=960", "Height=540", "Depth=32", "MSAA=0",
                "[Audio]", "MusicVolume=0", "SfxVolume=0"
            });
        }

        // The same integrated host can run under either Windows filename.
        // Importing re3.exe by name from gta3.exe can map a second image
        // with separate native state, even when both files are hard links.
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        static extern IntPtr GetModuleHandle(string name);

        [DllImport("kernel32.dll", ExactSpelling = true, CharSet = CharSet.Ansi)]
        static extern IntPtr GetProcAddress(IntPtr module, string name);

        static Delegate HostExport(string name, Type signature)
        {
            IntPtr address = GetProcAddress(GetModuleHandle(null), name);
            if (address == IntPtr.Zero) throw new EntryPointNotFoundException(name);
            return Marshal.GetDelegateForFunctionPointer(address, signature);
        }

        [UnmanagedFunctionPointer(CallingConvention.Winapi)]
        delegate int PlayGame(string arguments);

        [UnmanagedFunctionPointer(CallingConvention.Winapi)]
        delegate int PrepareLive([MarshalAs(UnmanagedType.LPStr)] string id, IntPtr result, int capacity);

        [UnmanagedFunctionPointer(CallingConvention.Winapi)]
        delegate void RegisterLive(PrepareLive prepare);

        static void LiveFailure(string session, Exception error)
        {
            try
            {
                string log = session + "-live.log";
                if (!File.Exists(log) || (File.GetAttributes(log) & FileAttributes.ReparsePoint) == 0)
                    File.AppendAllText(log, DateTime.UtcNow.ToString("o") + " " + error + Environment.NewLine);
            }
            catch (Exception) { } // No managed exception may escape the reverse P/Invoke.
        }

        // Ungrouped Classic entries and linked switches use the same winner
        // resolver. Tell native dispatch when no model stream can have changed.
        static string DirectReader(string id)
        {
            switch (id)
            {
                case "e3-handling": return "handling";
                case Collection.BetaMenuColours: return "menu";
                case "beta-sideways-hand": case "beta-gang-sprint": return "animations";
                case "beta-teaser-sounds": case "e3-effects": return "sounds";
                case "beta-radios-lite": case "beta-police-radio": return "audio";
                case "alpha-weather": return "weather";
                case "e3-water": case "e3-particles": return "world";
                default: return null;
            }
        }

        internal static bool SimpleReader(string id)
        {
            if (DirectReader(id) != null) return true;
            switch (id)
            {
                case "e3-weather": case "pack-beta-world": case "beta-alpha-sidearms":
                case "pack-beta-animations": case "pack-beta-sounds": case "pack-beta-audio":
                case "beta-darkel": case "pack-beta-loading": case "iii-beta-demo": case "beta-paramedic":
                    return true;
                default: return false;
            }
        }

        // A live reader asks only for the data it consumes. Never launch another
        // session, build a second profile or stage executable files here.
        internal static string ResolveFiles(string session, string id, Dictionary<string, string> originals,
                                            IEnumerable<Mod> enabled, bool story, string delivery)
        {
            var files = new List<string>();
            bool script = false;
            string reader = DirectReader(id);
            switch (reader ?? id)
            {
                case "handling": files.Add(@"data\handling.cfg"); break;
                case "menu": files.Add(@"models\menu.txd"); break;
                case "weather":
                case "e3-weather": files.Add(@"data\timecyc.dat"); break;
                case "world":
                case "pack-beta-world":
                    files.AddRange(new[] { @"data\timecyc.dat", @"data\particle.cfg", @"data\water.dat", @"data\waterpro.dat" });
                    break;
                case "beta-alpha-sidearms":
                    files.AddRange(new[] { @"models\generic\weapons.dff", @"models\misc.txd" });
                    break;
                case "animations":
                case "pack-beta-animations": files.Add(@"anim\ped.ifp"); break;
                case "sounds":
                case "pack-beta-sounds": files.AddRange(new[] { @"audio\sfx.SDT", @"audio\sfx.RAW" }); break;
                case "audio":
                case "pack-beta-audio":
                    files.AddRange(new[] { @"audio\head.wav", @"audio\lips.wav", @"audio\police.wav" });
                    if (story) files.AddRange(new[] { @"audio\a3_ss.wav", @"audio\c1_tex.mp3" });
                    break;
                case "beta-darkel": return session;
                case "pack-beta-loading": files.Add(@"txd\loadsc0.txd"); break;
                case "iii-beta-demo":
                case "beta-paramedic":
                    script = true;
                    files.Add(@"data\main.scm");
                    break;
                default: throw new InvalidDataException("No live data reader for " + id);
            }
            if (script || (story && id == "pack-beta-audio"))
                foreach (string language in new[] { "american", "french", "german", "italian", "spanish", "polish", "russian", "japanese" })
                {
                    string key = @"TEXT\" + language + ".gxt";
                    if (originals.ContainsKey(key)) files.Add(key);
                }

            string live = Path.Combine(session, "collection-live");
            string root = Path.Combine(live, "priority");
            foreach (string folder in new[] { session, live, root })
                if (Directory.Exists(folder) && (File.GetAttributes(folder) & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("Linked live data directory.");
            if (Directory.Exists(root)) BetaSession.CheckTree(root);
            var ordered = ModPriorities.Ordered(enabled).ToArray();
            foreach (string key in files)
            {
                string source;
                originals.TryGetValue(key, out source);
                bool unique = originals.Keys.Count(k => String.Equals(Path.GetFileName(k), Path.GetFileName(key),
                    StringComparison.OrdinalIgnoreCase)) == 1;
                var patches = new List<string>();
                // Match DropInMods.Apply. Resolve the whole dictionary before
                // applying named textures at its priority or higher.
                int sourcePriority = 0;
                foreach (var mod in ordered)
                {
                    string path = DropInMods.LiveSource(mod, key, unique);
                    if (path != null) { source = path; sourcePriority = mod.Priority; }
                }
                foreach (var mod in ordered)
                {
                    if (mod.Priority < sourcePriority) continue;
                    string patch;
                    if (mod.DropInAssets != null && mod.DropInAssets.TryGetValue(@"texture-overlays\" + key, out patch))
                        patches.Add(patch);
                }
                if (source == null || (File.GetAttributes(source) & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("Missing or linked live data: " + key);
                string target = Path.Combine(root, key);
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                // Never overwrite an existing link, including an open audio bank.
                if (File.Exists(target)) File.Delete(target);
                if (key.StartsWith(@"audio\"))
                {
                    var handles = new List<FileStream>();
                    try { Collection.LinkOrCopy(source, target, handles); }
                    finally { foreach (var handle in handles) handle.Dispose(); }
                }
                else
                {
                    string original;
                    if (!key.StartsWith(@"TEXT\") || !originals.TryGetValue(key, out original) ||
                        source == original || !FrontendText.RestoreMissingLabels(source, original, target))
                        File.Copy(source, target);
                    if (patches.Count > 0) DropInMods.MergeTextureOverlays(target, patches);
                }
            }
            if (script && story)
            {
                BetaJobs.StageScript(root, enabled);
                if (delivery != null) BetaJobs.StageDelivery(root, delivery);
            }
            if (reader != null)
            {
                var hints = Path.Combine(root, "collection-readers.txt");
                File.Delete(hints);
                File.WriteAllLines(hints, new[] { "direct", reader });
            }
            return root;
        }

        internal static void UpdateSelection(Edition edition, List<Mod> enabled)
        {
            // A disabled prerequisite can suspend downstream providers even
            // though the corresponding menu rows still contain the user's choices.
            var active = new HashSet<string>(enabled.Select(m => m.Id));
            if (active.Contains(Collection.BetaMenuColours) && PortableBeta.Active(edition))
                active.Add(CollectionModProfile.MenuColours);
            Environment.SetEnvironmentVariable("GTA_COLLECTION_ACTIVE", "|" + String.Join("|", active) + "|");
            Environment.SetEnvironmentVariable("GTA_COLLECTION_III_BETA", active.Contains("iii-beta-demo") ? "1" : "0");
            Environment.SetEnvironmentVariable("GTA_COLLECTION_BETA_VEGETATION", active.Contains("beta-no-vegetation") ? "1" : "0");
            Environment.SetEnvironmentVariable("GTA_COLLECTION_VEHICLE_ANTENNAS", active.Contains("rc-vehicle-antennas") ? "1" : "0");
        }

        internal static int EnterGame(ProcessStartInfo settings, Func<string, string> resolve)
        {
            var play = (PlayGame)HostExport("CollectionPlay", typeof(PlayGame));
            var register = (RegisterLive)HostExport("CollectionRegisterLive", typeof(RegisterLive));
            string cwd = Environment.CurrentDirectory;
            string session = settings.WorkingDirectory;
            int busy = 0;
            PrepareLive prepare = (id, result, capacity) => {
                if (Interlocked.Exchange(ref busy, 1) != 0) return 0;
                try
                {
                    string root = resolve(id);
                    var path = Encoding.Default.GetBytes(root);
                    if (capacity <= path.Length || result == IntPtr.Zero || Encoding.Default.GetString(path) != root)
                        throw new IOException("Cannot represent the live data path.");
                    Marshal.Copy(path, 0, result, path.Length);
                    Marshal.WriteByte(result, path.Length, 0);
                    return 1;
                }
                catch (Exception ex) { LiveFailure(session, ex); return 0; }
                finally { Interlocked.Exchange(ref busy, 0); }
            };
            // Keep the session lock, archive handles and save recovery scope alive
            // until the native game returns to the same launcher stack.
            try
            {
                register(resolve == null ? null : prepare);
                Environment.CurrentDirectory = settings.WorkingDirectory;
                foreach (string key in settings.EnvironmentVariables.Keys)
                    if (key.StartsWith("GTA_COLLECTION_", StringComparison.OrdinalIgnoreCase))
                        Environment.SetEnvironmentVariable(key, settings.EnvironmentVariables[key]);
#if !RNC_PLAYER
                if (Verify)
                {
                    Environment.SetEnvironmentVariable("ALSOFT_DRIVERS", "null");
                    return play("rnc.exe --verify-beta");
                }
#endif

                string state = Path.Combine(Collection.Root, ".cache", "audio-" + Path.GetFileName(settings.WorkingDirectory) + ".txt");
                using (var stop = new ManualResetEvent(false))
                using (var self = Process.GetCurrentProcess())
                {
                    int pid = self.Id;
                    var audio = new Thread(() => FocusAudio.Monitor(pid, state, stop));
                    audio.IsBackground = true;
                    audio.Start();
                    try { return play("rnc.exe " + settings.Arguments); }
                    finally { stop.Set(); audio.Join(); }
                }
            }
            finally
            {
                register(null);
                GC.KeepAlive(prepare);
                Environment.CurrentDirectory = cwd;
            }
        }
    }
}
