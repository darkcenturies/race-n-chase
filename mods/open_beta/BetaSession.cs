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

        static void RejectLink(string path)
        {
            FileAttributes attributes;
            try { attributes = File.GetAttributes(path); }
            catch (FileNotFoundException) { return; }
            catch (DirectoryNotFoundException) { return; }
            if ((attributes & FileAttributes.ReparsePoint) != 0)
                throw new IOException("Cannot recover through a link: " + path);
        }

        internal static void CheckProfile(string profile)
        {
            string edition = Path.GetDirectoryName(profile);
            RejectLink(Path.GetDirectoryName(edition));
            RejectLink(edition);
            RejectLink(profile);
        }

        static void Preserve(string session)
        {
            // Older builds did not record the save variant. Never guess or overwrite.
            string root = Path.Combine(Path.GetDirectoryName(Path.GetDirectoryName(session)), "Recovered");
            RejectLink(root);
            Directory.CreateDirectory(root);
            Directory.Move(session, Path.Combine(root, Path.GetFileName(session) + "-" + Guid.NewGuid().ToString("N")));
        }

        internal static void Recover(string session, string edition)
        {
            if (!Directory.Exists(session)) return;
            CheckTree(session);
            RecoverChecked(session, edition, false);
        }

        // Standalone now runs in place. Only older players used .play, and
        // some left no owner record. Discard disposable files only when idle.
        internal static void RecoverPlay(string session, string edition)
        {
            RejectLink(Path.GetDirectoryName(session));
            if (!Directory.Exists(session)) return;
            CheckTree(session);
            string saves = Path.Combine(session, "userfiles");
            if (File.Exists(Path.Combine(session, Owner)) || Directory.Exists(saves)
                || File.Exists(saves) || File.Exists(Path.Combine(session, "re3.ini")))
            {
                RecoverChecked(session, edition, false);
                return;
            }
            CheckIdle(session);
            Directory.Delete(session, true);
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
            CheckProfile(original);
            string saves = Path.Combine(session, "userfiles");
            if (!Directory.Exists(original) || File.Exists(saves))
            {
                Preserve(session);
                return;
            }
            string target = Path.Combine(original, "userfiles");
            string ini = Path.Combine(session, "re3.ini");
            string dest = Path.Combine(original, "re3.ini");
            RejectLink(dest);
            if (Directory.Exists(saves))
            {
                RejectLink(target);
                if (Directory.Exists(target) || File.Exists(target)) { Preserve(session); return; }
                Directory.Move(saves, target);
            }
            if (File.Exists(ini))
            {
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
