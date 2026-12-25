using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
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
                if (AdoptUnmarked(session, edition, keepMount)) return;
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
#if RNC_STANDALONE
            string target = FirstLaunch.UserFilesForProfile(edition, lines[1]);
            if (Directory.Exists(saves))
            {
                if (!Directory.Exists(target) && !File.Exists(target))
                    Directory.Move(saves, target);
                else
                {
                    FirstLaunch.CopyMissing(saves, target, false);
                    Directory.Delete(saves, true);
                }
            }
#else
            string target = Path.Combine(original, "userfiles");
            if (Directory.Exists(saves))
            {
                if (Directory.Exists(target) || File.Exists(target)) { Preserve(session); return; }
                Directory.Move(saves, target);
            }
#endif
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

        // Older leftover folders may lack a session record. Restore saves when
        // the destination is unambiguous, otherwise keep them in Recovered.
        static bool AdoptUnmarked(string session, string edition, bool keepMount)
        {
            string saves = Path.Combine(session, "userfiles");
            if (!Directory.Exists(edition) || (File.GetAttributes(edition) & FileAttributes.ReparsePoint) != 0)
                return false;
            string[] variants = Directory.GetDirectories(edition)
                .Select(Path.GetFileName)
                .Where(name => Regex.IsMatch(name, @"\A[a-zA-Z0-9_-]+\z"))
                .ToArray();
            string variant = variants.Length == 1 ? variants[0] :
                variants.Length == 0 || variants.Any(name => String.Equals(name, "classic", StringComparison.OrdinalIgnoreCase))
                    ? "classic" : null;
            if (variant == null) return false;
            string original = Path.Combine(edition, variant);
            Directory.CreateDirectory(original);
            if ((File.GetAttributes(original) & FileAttributes.ReparsePoint) != 0) return false;
#if RNC_STANDALONE
            string target = FirstLaunch.UserFilesForProfile(edition, variant);
            if (Directory.Exists(saves))
            {
                if (!Directory.Exists(target) && !File.Exists(target))
                    Directory.Move(saves, target);
                else
                {
                    FirstLaunch.CopyMissing(saves, target, false);
                    Directory.Delete(saves, true);
                }
            }
#else
            string target = Path.Combine(original, "userfiles");
            if (Directory.Exists(saves))
            {
                if (Directory.Exists(target) || File.Exists(target)) return false;
                Directory.Move(saves, target);
            }
#endif
            string ini = Path.Combine(session, "re3.ini");
            string dest = Path.Combine(original, "re3.ini");
            if (File.Exists(ini) && !File.Exists(dest) && new FileInfo(ini).Length != 0)
                Collection.ReplaceFile(ini, dest);
            if (keepMount)
            {
                string marker = Path.Combine(session, Owner);
                if (File.Exists(marker)) File.Delete(marker);
            }
            else Directory.Delete(session, true);
            return true;
        }
    }
}
