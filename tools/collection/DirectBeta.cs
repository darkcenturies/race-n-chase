// Linked into the Windows Collection host. Both Beta shortcuts use the same
// module. Non-Beta editions continue to use their existing launcher.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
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
        delegate int PrepareLive(IntPtr result, int capacity);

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

        static int ComposeLive(string alternate, Action<ProcessStartInfo> compose, IntPtr result, int capacity)
        {
            var path = Encoding.Default.GetBytes(alternate);
            if (capacity <= path.Length || result == IntPtr.Zero || Encoding.Default.GetString(path) != alternate)
                throw new IOException("The native player cannot represent the live staging path.");
            var stage = new ProcessStartInfo { WorkingDirectory = alternate, UseShellExecute = false };
            // Only publish keys explicitly set by the resource composer. Retain the
            // running game's mod menu, trainer profile, session and save locations.
            stage.EnvironmentVariables.Clear();
            compose(stage);
            var prior = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                foreach (string key in stage.EnvironmentVariables.Keys)
                {
                    if (!key.StartsWith("GTA_COLLECTION_", StringComparison.OrdinalIgnoreCase) ||
                        key.Equals("GTA_COLLECTION_MOD_MENU", StringComparison.OrdinalIgnoreCase) ||
                        key.StartsWith("GTA_COLLECTION_TRAINER_", StringComparison.OrdinalIgnoreCase)) continue;
                    prior[key] = Environment.GetEnvironmentVariable(key);
                    Environment.SetEnvironmentVariable(key, stage.EnvironmentVariables[key]);
                }
                Marshal.Copy(path, 0, result, path.Length);
                Marshal.WriteByte(result, path.Length, 0);
                return 1;
            }
            catch
            {
                foreach (var item in prior) Environment.SetEnvironmentVariable(item.Key, item.Value);
                throw;
            }
        }

        internal static int Play(ProcessStartInfo settings, Action<ProcessStartInfo> compose)
        {
            var play = (PlayGame)HostExport("CollectionPlay", typeof(PlayGame));
            var register = (RegisterLive)HostExport("CollectionRegisterLive", typeof(RegisterLive));
            string cwd = Environment.CurrentDirectory;
            string session = settings.WorkingDirectory;
            string alternate = Path.Combine(Path.GetDirectoryName(session), "L" + Guid.NewGuid().ToString("N").Substring(0, 12));
            int busy = 0;
            PrepareLive prepare = (result, capacity) => {
                if (Interlocked.Exchange(ref busy, 1) != 0) return 0;
                try { return ComposeLive(alternate, compose, result, capacity); }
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
                try { BetaMount.DiscardAlternate(session, alternate); }
                catch (Exception ex) { LiveFailure(session, ex); }
            }
        }
    }
}
