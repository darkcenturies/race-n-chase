// Linked into the Windows Collection host. Both Beta shortcuts use the same
// module. Non-Beta editions continue to use their existing launcher.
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
    internal static class DirectBeta
    {
        internal static bool Verify;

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
                "[Display]", "GPS=0", "DrawDistance=0.800000", "[VideoMode]",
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

        // A live reader asks only for the data it consumes. Never launch another
        // session, build a second profile or stage executable files here.
        internal static string ResolveFiles(string session, string id, Dictionary<string, string> originals,
                                            IEnumerable<Mod> enabled, bool story, string delivery)
        {
            var files = new List<string>();
            bool script = false;
            switch (id)
            {
                case "e3-weather": files.Add(@"data\timecyc.dat"); break;
                case "pack-beta-world":
                    files.AddRange(new[] { @"data\timecyc.dat", @"data\particle.cfg", @"data\water.dat", @"data\waterpro.dat" });
                    break;
                case "beta-alpha-sidearms":
                    files.AddRange(new[] { @"models\generic\weapons.dff", @"models\misc.txd" });
                    break;
                case "pack-beta-animations": files.Add(@"anim\ped.ifp"); break;
                case "pack-beta-sounds": files.AddRange(new[] { @"audio\sfx.SDT", @"audio\sfx.RAW" }); break;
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
                foreach (var mod in ordered)
                {
                    string path = DropInMods.LiveSource(mod, key, unique);
                    if (path != null) { source = path; patches.Clear(); }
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
            return root;
        }

        internal static void UpdateActive(string[] members, IEnumerable<Mod> enabled)
        {
            const string key = "GTA_COLLECTION_ACTIVE";
            var active = new HashSet<string>((Environment.GetEnvironmentVariable(key) ?? "").Split(
                new[] { '|' }, StringSplitOptions.RemoveEmptyEntries));
            active.ExceptWith(members);
            active.UnionWith(enabled.Select(m => m.Id).Where(members.Contains));
            Environment.SetEnvironmentVariable(key, "|" + String.Join("|", active) + "|");
            if (members.Contains("iii-beta-demo"))
                Environment.SetEnvironmentVariable("GTA_COLLECTION_III_BETA", active.Contains("iii-beta-demo") ? "1" : "0");
        }

        internal static int Play(ProcessStartInfo settings, Func<string, string> resolve)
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
                register(prepare);
                Environment.CurrentDirectory = settings.WorkingDirectory;
                foreach (string key in settings.EnvironmentVariables.Keys)
                    if (key.StartsWith("GTA_COLLECTION_", StringComparison.OrdinalIgnoreCase))
                        Environment.SetEnvironmentVariable(key, settings.EnvironmentVariables[key]);
                if (Verify)
                {
                    Environment.SetEnvironmentVariable("ALSOFT_DRIVERS", "null");
                    return play("re3.exe --verify-beta");
                }
                string state = Path.Combine(Collection.Root, ".cache", "audio-" + Path.GetFileName(settings.WorkingDirectory) + ".txt");
                using (var stop = new ManualResetEvent(false))
                using (var self = Process.GetCurrentProcess())
                {
                    int pid = self.Id;
                    var audio = new Thread(() => FocusAudio.Monitor(pid, state, stop));
                    audio.IsBackground = true;
                    audio.Start();
                    try { return play("re3.exe " + settings.Arguments); }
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
