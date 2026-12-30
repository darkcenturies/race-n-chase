using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;

namespace GtaCollection
{
    // One stable set of filesystem links per Beta. Mod Loader sees regular files.
    // The launcher only composes resources that require multiple inputs.
    internal sealed class BetaMount
    {
        const string Owner = ".beta-mount";
        const string Receipt = ".beta-inputs";
        const string Marker = "Collection Beta mount 1";
        readonly string root;
        readonly bool liveLayer;
        string key;
        internal bool Started;
        internal readonly Dictionary<string,string> Streams = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);

        internal static bool Supported(string root, string engine)
        {
#if PORTABLE_BETA
            string loader = root;
#else
            string loader = File.Exists(Path.Combine(root, @"modloader\modloader.asi")) ? root : Path.Combine(root, "runtime", engine);
#endif
            return File.Exists(Path.Combine(loader, @"modloader\.data\plugins\gta3\std.stream.dll"));
        }

        internal static bool Model(string path)
        {
            return path.EndsWith(".txd", StringComparison.OrdinalIgnoreCase) || path.EndsWith(".dff", StringComparison.OrdinalIgnoreCase);
        }

        internal static bool Linkable(string path)
        {
            switch (Path.GetExtension(path).ToLowerInvariant())
            {
                case ".ini": case ".log": case ".set": case ".cfg": case ".txt": return false;
                default: return true;
            }
        }

        // A live reader uses the identical streaming rules but never opens,
        // invalidates or recovers a launch mount.
        internal BetaMount(string emptyLayer)
        {
            if (Directory.Exists(emptyLayer)) throw new IOException("Live layer already exists.");
            liveLayer = true;
            root = emptyLayer;
            Directory.CreateDirectory(root);
        }

        internal BetaMount(string folder, string edition)
        {
            root = folder;
            for (var dir = new DirectoryInfo(root); dir != null && dir.FullName != Collection.Root; dir = dir.Parent)
                if (dir.Exists && (dir.Attributes & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("Linked Beta mount: " + dir.FullName);
            if (!Directory.Exists(root)) return;
            BetaSession.CheckTree(root);
            if (!File.Exists(Path.Combine(root, Owner)) || File.ReadAllText(Path.Combine(root, Owner)) != Marker)
                throw new IOException("Unrecognized directory at " + root);
            if (File.Exists(Path.Combine(root, BetaSession.Owner)))
                BetaSession.RecoverChecked(root, edition, true);
            else
            {
                BetaSession.CheckIdle(root);
                // Earlier standalone builds wrote this diagnostic into the mount
                // even though saves live beside the player. Keep rejecting any
                // other entry, including directories, before a possible reset.
                var saves = new DirectoryInfo(Path.Combine(root, "userfiles"));
                if (saves.Exists && saves.EnumerateFileSystemInfos().Any(entry =>
                    !(entry is FileInfo) || !String.Equals(entry.Name, "graphics-backend.log",
                                                          StringComparison.OrdinalIgnoreCase)))
                    throw new IOException("Unexpected saves in " + root);
            }
        }

        // A live toggle writes new copies here for the running game. On
        // relaunch the selected files come from the normal mod list again.
        // Leave the other collection-live folders (authored variants) alone.
        void ClearLiveOutputs(bool shuttingDown = false)
        {
            string live = Path.Combine(root, "collection-live");
            if (!Directory.Exists(live)) return;
#if INTEGRATED_BETA
            Collection.ClearLiveLayers(root);
#endif
            foreach (string name in new[] { "beta-options", "priority", "beta-stream", "pack-beta-audio", "pack-beta-sounds" })
            {
                // Audio decoders can keep these banks open until process exit.
                // Clear their links on the next launch, after checking ownership.
                if (shuttingDown && (name == "pack-beta-audio" || name == "pack-beta-sounds")) continue;
                string folder = Path.Combine(live, name);
                if (Directory.Exists(folder)) Directory.Delete(folder, true);
            }
            foreach (string file in Directory.EnumerateFiles(live, "city*"))
            {
                string name = Path.GetFileName(file);
                if (name == "city.dat" || (name.Length > 8 && name.EndsWith(".col", StringComparison.OrdinalIgnoreCase)
                    && name.Substring(4, name.Length - 8).All(Char.IsDigit))) File.Delete(file);
            }
        }

        static bool RuntimeOnly(Mod mod)
        {
            if (mod.DropInAssets != null || !String.IsNullOrEmpty(mod.NativeFolder) ||
                !String.IsNullOrEmpty(mod.MountAs)) return false;
            switch (mod.NativeFeature)
            {
                case "manual-reload": case "e3-light-glows": case "e3-colour-filter":
                case "e3-ambient-occlusion": case "e3-lit-tiles": case "beta-no-light-streaks":
                case "beta-door-cover": case "beta-blast-light": case "beta-impact-blood": case "beta-detached-heads": case "beta-shot-kick": case "beta-player-walk":
                case "beta-manana-horn": case "beta-gold-bullion": case "beta-yakuza-trim": case "beta-bagels":
                case "beta-space-paint": case "beta-lc-plates": case "beta-donkey-magazine":
                case "beta-no-camera-shake": case "beta-headlight-flares": return !Directory.Exists(mod.AssetRoot);
                default: return false;
            }
        }

        static void Stamp(StringBuilder data, FileInfo file)
        {
            data.Append(file.FullName).Append('|').Append(file.Length).Append('|')
                .Append(file.CreationTimeUtc.Ticks).Append('|').Append(file.LastWriteTimeUtc.Ticks).AppendLine();
        }

        static void StampFiles(StringBuilder data, IEnumerable<string> paths)
        {
            // Mod folders and the original audio directory can contain hundreds
            // of entries. Use one metadata read per large folder, in input order.
            var metadata = new Dictionary<string, FileInfo>(StringComparer.OrdinalIgnoreCase);
            foreach (var group in paths.GroupBy(Path.GetDirectoryName, StringComparer.OrdinalIgnoreCase))
                if (group.Count() >= 12)
                    foreach (var file in new DirectoryInfo(group.Key).EnumerateFiles())
                        metadata[file.FullName] = file;
            foreach (var path in paths)
            {
                FileInfo info;
                Stamp(data, metadata.TryGetValue(path, out info) ? info : new FileInfo(path));
            }
        }

        static void Tree(StringBuilder data, string folder)
        {
            if (String.IsNullOrEmpty(folder)) return;
            var dir = new DirectoryInfo(folder);
            if (!dir.Exists) return;
            if ((dir.Attributes & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Linked asset folder: " + folder);
            var children = new List<string>();
            foreach (var entry in dir.EnumerateFileSystemInfos())
            {
                if (entry is DirectoryInfo) children.Add(entry.FullName);
                else Stamp(data, (FileInfo)entry);
            }
            foreach (var child in children) Tree(data, child);
        }

        static void ModInputs(StringBuilder data, Mod mod)
        {
            data.Append(mod.Id).Append('|').Append(mod.Priority).Append('|').AppendLine(mod.Name);
            if (mod.DropInAssets != null)
                StampFiles(data, mod.DropInAssets.Values);
            else Tree(data, mod.AssetRoot);
        }

#if RNC_STANDALONE
        // A launcher update always invalidates its old mount. Recognize it
        // before opening thousands of files that cannot be reused. A matching
        // prefix is only a hint to start the normal inventory and lock pass.
        static readonly string BuildPrefix = typeof(BetaMount).Module.ModuleVersionId.ToString("N") + ":";

        static string[] ReadInputs(List<Mod> available)
        {
            // Read all sources afresh, then compose the exact discovery order.
            var stamps = new string[available.Count];
            try
            {
                var options = new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = 4 };
                System.Threading.Tasks.Parallel.For(0, available.Count, options, i => {
                    var stamp = new StringBuilder();
                    ModInputs(stamp, available[i]);
                    stamps[i] = stamp.ToString();
                });
            }
            catch (AggregateException error) { throw error.GetBaseException(); }
            return stamps;
        }

        // Start the expensive inventory and read locks while the profile
        // builds the list of expected files. No session can use these locks
        // until its input key and the full ordered file list both agree.
        internal sealed class PendingInventory : IDisposable
        {
            readonly List<FileStream> locks = new List<FileStream>();
            readonly System.Threading.Tasks.Task<string[]> scan;

            readonly System.Threading.Tasks.Task<string[]> inputs;

            internal string[] Inputs(List<Mod> available)
            {
                return inputs == null ? ReadInputs(available) : inputs.GetAwaiter().GetResult();
            }

            internal PendingInventory(BetaMount mount, List<Mod> available)
            {
                string receipt = Path.Combine(mount.root, Receipt);
                if (!File.Exists(receipt)) return;
                mount.ClearLiveOutputs();
                // Selection and restoration are complete. Read the mod folders
                // while the owner builds the overlay, before it writes any files.
                if (available != null)
                    inputs = System.Threading.Tasks.Task.Run(() => ReadInputs(available));
                using (var reader = File.OpenText(receipt))
                    if (!(reader.ReadLine() ?? "").StartsWith(BuildPrefix, StringComparison.Ordinal)) return;
                scan = System.Threading.Tasks.Task.Run(() => {
                    var files = new List<FileInfo>();
                    var lines = mount.Inventory(files).ToArray();
                    LockInventory(files, locks);
                    return lines;
                });
            }

            internal bool Take(string[] expected, string inputKey, List<FileStream> handles)
            {
                if (scan == null) return false;
                var actual = scan.GetAwaiter().GetResult();
                if (expected.Length < 2 || expected[0] != inputKey || !expected.Skip(2).SequenceEqual(actual))
                    return false;
                handles.AddRange(locks);
                locks.Clear();
                return true;
            }

            public void Dispose()
            {
                if (inputs != null && !inputs.IsCompleted)
                    try { inputs.Wait(); } catch (AggregateException) { }
                if (scan != null && !scan.IsCompleted)
                    try { scan.Wait(); } catch (AggregateException) { }
                foreach (var stream in locks) stream.Dispose();
                locks.Clear();
            }
        }

        PendingInventory prepared;
        internal PendingInventory BeginInventory(List<Mod> available = null)
        {
            return prepared = new PendingInventory(this, available);
        }
#endif

        internal bool Open(Dictionary<string,string> files, List<Mod> available, List<Mod> enabled,
                           string profile, List<FileStream> handles, out bool hud, string liveInterface = "")
        {
            hud = false;
            var data = new StringBuilder();
            data.AppendLine(typeof(BetaMount).Module.ModuleVersionId.ToString());
            data.AppendLine(liveInterface);
#if RNC_STANDALONE
            var stamps = prepared == null ? ReadInputs(available) : prepared.Inputs(available);
            foreach (var stamp in stamps) data.Append(stamp);
#else
            foreach (var mod in available) ModInputs(data, mod);
#endif
            foreach (var mod in enabled) if (!RuntimeOnly(mod)) data.AppendLine(mod.Id);
            var mounted = files.Where(p => !p.Key.Equals(@"modloader\.data\config.ini",
                StringComparison.OrdinalIgnoreCase)).ToList();
            foreach (var file in mounted) data.AppendLine(file.Key);
            StampFiles(data, mounted.Select(p => p.Value));
            Tree(data, Path.Combine(profile, "claude"));
            Tree(data, Path.Combine(profile, "skins"));
#if PORTABLE_BETA
            Tree(data, Path.Combine(Collection.Root, @"modloader\Characters\Claude Outfits"));
#endif
#if RNC_STANDALONE
            using (var hash = new SHA256Cng())
#else
            using (var hash = SHA256.Create())
#endif
                key = Convert.ToBase64String(hash.ComputeHash(Encoding.UTF8.GetBytes(data.ToString())));
#if RNC_STANDALONE
            key = BuildPrefix + key;
#endif
            string receipt = Path.Combine(root, Receipt);
            if (File.Exists(receipt))
            {
#if RNC_STANDALONE
                using (var pending = prepared ?? BeginInventory())
                {
                    prepared = null;
                    string[] lines = File.ReadAllLines(receipt);
                    if (pending.Take(lines, key, handles))
                    {
                        hud = lines[1] == "1";
                        return true;
                    }
                }
#else
                ClearLiveOutputs();
                string[] lines = File.ReadAllLines(receipt);
                if (lines.Length >= 2 && lines[0] == key && lines.Skip(2).SequenceEqual(Inventory(handles)))
                {
                    hud = lines[1] == "1";
                    return true;
                }
#endif
                foreach (var file in handles) file.Dispose();
                handles.Clear();
            }
            if (Directory.Exists(root))
            {
                // Invalidate before changing a single input. Retain the loose
                // stream directory only. Each reused link must prove identity.
                File.Delete(receipt);
                ResetFolder(root, new[] { "modloader", "collection-streams", "gta3.img" }, 0);
            }
            else
            {
                Directory.CreateDirectory(root);
                File.WriteAllText(Path.Combine(root, Owner), Marker);
            }
            return false;
        }

        void ResetFolder(string folder, string[] keep, int depth)
        {
            foreach (var entry in new DirectoryInfo(folder).EnumerateFileSystemInfos())
            {
                var directory = entry as DirectoryInfo;
                if (directory != null)
                {
                    if (depth < keep.Length && directory.Name == keep[depth])
                        ResetFolder(directory.FullName, keep, depth + 1);
                    else directory.Delete(true);
                }
                else if (depth == keep.Length && Model(entry.Name)) previous.Add(entry.Name);
                else if (depth != 0 || entry.Name != Owner) entry.Delete();
            }
        }

        static bool Report(string path)
        {
            if (path.IndexOf('\\') >= 0) return false;
            return path == "live-smoke.txt" || path == "live-errors.txt" || path == "regular-mods.txt" ||
                path == "claude-smoke.txt" || path == "newgame-smoke.txt" || path == "scene-smoke.txt" ||
                (path.StartsWith("verify-", StringComparison.OrdinalIgnoreCase) &&
                 (path.EndsWith(".ppm", StringComparison.OrdinalIgnoreCase) || path.EndsWith(".txt", StringComparison.OrdinalIgnoreCase)));
        }

        // Reopen read locks on linked assets. Do not retain game-written state
        // in the receipt or mistake a player preference change for a mod edit.
#if RNC_STANDALONE
        IEnumerable<string> Inventory(List<FileInfo> pending)
#else
        IEnumerable<string> Inventory(List<FileStream> handles)
#endif
        {
            foreach (var file in new DirectoryInfo(root).EnumerateFiles("*", SearchOption.AllDirectories))
            {
                string path = file.FullName.Substring(root.Length + 1);
                if (path.StartsWith(".") || Report(path) || path == "collection-mod-catalog.txt" ||
                    path == "collection-mod-changes.txt" || path == "collection-renderer-error.txt" ||
                    path.EndsWith(".ini", StringComparison.OrdinalIgnoreCase) ||
                    path.EndsWith(".log", StringComparison.OrdinalIgnoreCase) ||
                    path.Equals(@"modloader\valkyrie-pixelgfx\gta2k-pixelgfx.val", StringComparison.OrdinalIgnoreCase) ||
                    path.EndsWith(".cache", StringComparison.OrdinalIgnoreCase)) continue;
#if RNC_STANDALONE
                if (pending != null) pending.Add(file);
#else
                if (handles != null) handles.Add(File.Open(file.FullName, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete));
#endif
                // Story can reshuffle the same sized artwork without a rebuild.
                bool slot = path.StartsWith(@"txd\loadsc", StringComparison.OrdinalIgnoreCase);
                yield return path + "|" + file.Length + "|" + (slot ? 0 : file.LastWriteTimeUtc.Ticks);
            }
        }

#if RNC_STANDALONE
        static void LockInventory(List<FileInfo> files, List<FileStream> handles)
        {
            // Only a matching receipt needs all of these locks. Keep each
            // successful handle until the session closes, as on first launch.
            var opened = new FileStream[files.Count];
            try
            {
                var options = new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = 4 };
                System.Threading.Tasks.Parallel.For(0, files.Count, options, i => {
                    var file = files[i];
                    var input = opened[i] = file.Open(FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
                    if (input.Length != file.Length)
                        throw new IOException("Mounted asset changed during startup: " + file.FullName);
                });
            }
            catch (AggregateException error)
            {
                foreach (var file in opened) if (file != null) file.Dispose();
                throw error.GetBaseException();
            }
            handles.AddRange(opened);
        }
#endif

        internal void Complete(bool hud)
        {
            string receipt = Path.Combine(root, Receipt);
            foreach (string name in previous) File.Delete(Path.Combine(StreamFolder, name));
            File.WriteAllLines(receipt + ".tmp", new[] { key, hud ? "1" : "0" }.Concat(Inventory(null)));
            File.Move(receipt + ".tmp", receipt);
        }

        internal void PrepareLaunch(string savedConfig)
        {
            foreach (var file in new[] { "re3.ini", "collection-mod-changes.txt", "collection-renderer-error.txt",
                PixelGfx.RuntimeFile, @"modloader\valkyrie-pixelgfx\gta2k-pixelgfx.val" })
                if (File.Exists(Path.Combine(root, file))) File.Delete(Path.Combine(root, file));
            if (File.Exists(savedConfig))
                Collection.ReplaceFile(savedConfig, Path.Combine(root, @"modloader\.data\config.ini"), sessionOnly: true);
        }

        internal void Close()
        {
            if (!Started) return;
            File.Delete(Path.Combine(root, BetaSession.Owner));
            // Keep temporary toggle data out of the next startup. Check the
            // tree again because native modules ran after the initial check.
            string live = Path.Combine(root, "collection-live");
            if (Directory.Exists(live))
            {
                BetaSession.CheckTree(live);
                ClearLiveOutputs(shuttingDown: true);
            }
        }

        readonly HashSet<string> previous = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        string StreamFolder { get { return Path.Combine(root, @"modloader\collection-streams\gta3.img"); } }

        [StructLayout(LayoutKind.Sequential)]
        struct FileId { public ulong Volume, Low, High; }

        [DllImport("kernel32.dll", EntryPoint = "GetFileInformationByHandleEx")]
        static extern bool Identity(Microsoft.Win32.SafeHandles.SafeFileHandle handle, int kind, out FileId id, int size);

        static bool KeepLink(string source, string target, List<FileStream> handles)
        {
            const int FileIdInfo = 18;
            int size = Marshal.SizeOf(typeof(FileId));
            FileId a, b;
            var input = File.Open(source, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
            try
            {
                using (var existing = File.Open(target, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete))
                    if (!Identity(input.SafeFileHandle, FileIdInfo, out a, size) ||
                        !Identity(existing.SafeFileHandle, FileIdInfo, out b, size) ||
                        (a.Low == 0 && a.High == 0) || a.Volume != b.Volume || a.Low != b.Low || a.High != b.High)
                        return false;
                handles.Add(input);
                input = null;
                return true;
            }
            finally { if (input != null) input.Dispose(); }
        }

        internal void ResetStreams()
        {
            // Only directory entries owned by this mount can be removed.
            if (Directory.Exists(StreamFolder))
                foreach (var name in Streams.Keys) File.Delete(Path.Combine(StreamFolder, name));
            Streams.Clear();
        }

        internal void PublishSources()
        {
            if (!liveLayer) throw new InvalidOperationException("Expected a live layer.");
            var rows = Streams.Where(pair => !pair.Value.StartsWith(root + "\\", StringComparison.OrdinalIgnoreCase))
                .Select(pair => pair.Key + "\t" + pair.Value);
            File.WriteAllLines(Path.Combine(root, "collection-stream-sources.txt"), rows, new UTF8Encoding(false));
        }

#if RNC_STANDALONE
        // The resolver has already chosen one file per case-insensitive name
        // in this priority group. Finish the group before a later one reads it.
        internal void StageModels(List<KeyValuePair<string,string>> models, List<FileStream> handles)
        {
            if (liveLayer || models.Count < 32)
            {
                foreach (var model in models) Stream(model.Key, model.Value, handles);
                return;
            }
            string folder = StreamFolder;
            Directory.CreateDirectory(folder);
            var opened = new List<FileStream>[models.Count];
            var destinations = new string[models.Count];
            try
            {
                var options = new System.Threading.Tasks.ParallelOptions { MaxDegreeOfParallelism = 4 };
                System.Threading.Tasks.Parallel.For(0, models.Count, options, i => {
                    var model = models[i];
                    var target = destinations[i] = Path.Combine(folder, model.Key);
                    var locks = opened[i] = new List<FileStream>(1);
                    bool prior = previous.Contains(model.Key);
                    if (prior && KeepLink(model.Value, target, locks)) return;
                    if (prior || Streams.ContainsKey(model.Key)) File.Delete(target);
                    Collection.LinkOrCopy(model.Value, target, locks);
                });
            }
            catch (AggregateException error)
            {
                foreach (var locks in opened)
                    if (locks != null) foreach (var file in locks) file.Dispose();
                throw error.GetBaseException();
            }
            for (int i = 0; i < models.Count; ++i)
            {
                previous.Remove(models[i].Key);
                Streams[models[i].Key] = destinations[i];
                handles.AddRange(opened[i]);
            }
        }
#endif

        internal void Stream(string name, string source, List<FileStream> handles)
        {
            string target = Path.Combine(StreamFolder, name);
            // Native readers take a complete, fresh index of the actual winners
            // every time. Only generated textures and extracted meshes depend on
            // temporary files and need links inside the published layer.
            if (liveLayer && !source.StartsWith(root + "\\", StringComparison.OrdinalIgnoreCase))
            {
                if (!Path.IsPathRooted(source) || source.IndexOfAny(new[] {'\t','\r','\n'}) >= 0 ||
                    (File.GetAttributes(source) & FileAttributes.ReparsePoint) != 0)
                    throw new InvalidDataException("Invalid live model source " + source);
                string previousSource;
                if (Streams.TryGetValue(name, out previousSource) &&
                    String.Equals(previousSource, target, StringComparison.OrdinalIgnoreCase)) File.Delete(target);
                Streams[name] = source;
                return;
            }
            if (liveLayer || Streams.Count == 0) Directory.CreateDirectory(StreamFolder);
            if (!previous.Remove(name) || !KeepLink(source, target, handles))
            {
                File.Delete(target);
                Collection.LinkOrCopy(source, target, handles);
            }
            Streams[name] = target;
        }
    }
}
