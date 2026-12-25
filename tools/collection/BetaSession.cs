using System;
using System.Diagnostics;
using System.IO;
using System.Text.RegularExpressions;

namespace GtaCollection
{
    // One session per mode, even when two installations have separate local profiles.
    internal static class BetaSession
    {
        internal const string Owner = "collection-session.txt";

        internal static IDisposable Lock(string session)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(session));
            try
            {
                return File.Open(session + ".lock", FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);
            }
            catch (IOException e)
            {
                throw new IOException("Cannot lock the " + Path.GetFileName(session)
                    + " session. Close any running copy before restarting.", e);
            }
        }

        static long Stamp(string profile)
        {
            string path = Path.Combine(profile, "re3.ini");
            return File.Exists(path) ? File.GetLastWriteTimeUtc(path).Ticks : 0;
        }

        internal static void Remember(string session, string profile)
        {
            // Complete the record before the only copy of userfiles leaves the profile.
            File.WriteAllLines(Path.Combine(session, Owner), new[] {
                Path.GetDirectoryName(profile), Path.GetFileName(profile), Stamp(profile).ToString()
            });
        }

        internal static void CheckIdle(string session)
        {
            foreach (string name in new[] { "gta3", "re3" })
            {
                string exe = Path.Combine(session, name + ".exe");
                if (!File.Exists(exe)) continue;
                // The child can outlive a closed launcher and its lock.
                foreach (var process in Process.GetProcessesByName(name))
                using (process)
                {
                    string path;
                    try { path = process.MainModule.FileName; }
                    catch (InvalidOperationException) { continue; } // Already exited.
                    if (String.Equals(path, exe, StringComparison.OrdinalIgnoreCase))
                        throw new IOException("The game is still running in " + session + ". Close it before restarting.");
                }
                using (File.Open(exe, FileMode.Open, FileAccess.Read, FileShare.None)) { }
            }
        }

        internal static void CheckTree(string folder)
        {
            if ((File.GetAttributes(folder) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Cannot recover through a linked folder: " + folder);
            foreach (var entry in new DirectoryInfo(folder).EnumerateFileSystemInfos())
            {
                FileAttributes attributes = entry.Attributes;
                if ((attributes & FileAttributes.ReparsePoint) != 0)
                    throw new IOException("Cannot recover through a link: " + entry);
                if ((attributes & FileAttributes.Directory) != 0) CheckTree(entry.FullName);
            }
        }

        static void Preserve(string session)
        {
            // Older builds did not record the save variant. Never guess or overwrite.
            string root = Path.Combine(Path.GetDirectoryName(Path.GetDirectoryName(session)), "Recovered");
            Directory.CreateDirectory(root);
            Directory.Move(session, Path.Combine(root, Path.GetFileName(session) + "-" + Guid.NewGuid().ToString("N")));
        }

        internal static void Recover(string session, string edition)
        {
            if (!Directory.Exists(session)) return;
            CheckTree(session);
            RecoverChecked(session, edition, false);
        }

        // Standalone play folders are disposable mounts. An interrupted launch
        // must return saves to the recorded profile and continue, not refuse to start.
        internal static void RecoverPlay(string session)
        {
            if (!Directory.Exists(session)) return;
            CheckTree(session);
            CheckIdle(session);
            string marker = Path.Combine(session, Owner);
            if (File.Exists(marker))
            {
                string[] lines = File.ReadAllLines(marker);
                string profiles = Path.Combine(Collection.Root, "profiles") + Path.DirectorySeparatorChar;
                if (lines.Length == 3 && Directory.Exists(lines[0]) &&
                    lines[0].StartsWith(profiles, StringComparison.OrdinalIgnoreCase) &&
                    (File.GetAttributes(lines[0]) & FileAttributes.ReparsePoint) == 0)
                {
                    RecoverChecked(session, lines[0], false);
                    return;
                }
            }
            // Older leftovers have no owner. Keep any saves instead of guessing.
            if (Directory.Exists(Path.Combine(session, "userfiles")))
            {
                Preserve(session);
                return;
            }
            try { Directory.Delete(session, true); }
            catch (IOException e)
            {
                throw new IOException("The previous session is still in use: " + session, e);
            }
        }

        // A linked mount can survive an interrupted session. Only release the
        // marker once both saves and preferences have returned to their owner.
        internal static void RecoverChecked(string session, string edition, bool keepMount)
        {
            CheckIdle(session);
            string marker = Path.Combine(session, Owner);
            string[] lines = File.Exists(marker) ? File.ReadAllLines(marker) : new string[0];
            long stamp;
            if (lines.Length != 3 || !String.Equals(edition, lines[0], StringComparison.OrdinalIgnoreCase)
                || !Regex.IsMatch(lines[1], @"\A[a-zA-Z0-9_-]+\z") || !Int64.TryParse(lines[2], out stamp))
            {
                Preserve(session);
                return;
            }
            string original = Path.Combine(edition, lines[1]);
            if (!Directory.Exists(original) || (File.GetAttributes(original) & FileAttributes.ReparsePoint) != 0)
            {
                Preserve(session);
                return;
            }
            string saves = Path.Combine(session, "userfiles");
            string target = Path.Combine(original, "userfiles");
            if (Directory.Exists(saves))
            {
                if (Directory.Exists(target) || File.Exists(target)) { Preserve(session); return; }
                Directory.Move(saves, target);
            }
            string ini = Path.Combine(session, "re3.ini");
            if (File.Exists(ini))
            {
                string dest = Path.Combine(original, "re3.ini");
                if (Stamp(original) != stamp || new FileInfo(ini).Length == 0)
                {
                    Preserve(session);
                    return;
                }
                Collection.ReplaceFile(ini, dest);
            }
            if (keepMount) File.Delete(marker);
            else Directory.Delete(session, true);
        }
    }
}
