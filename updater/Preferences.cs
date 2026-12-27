using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace RaceNChase.Updater
{
    // This history selects a folder and channel. Package verification is independent.
    internal sealed class Preferences
    {
        static string LayoutFile(string root)
        {
            string path = Local(Path.Combine(root, @"engine\layout.gz"));
            return File.Exists(path) ? path : Local(Path.Combine(root, @"modloader\.data\layout.gz"));
        }
        static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        readonly string file;
        readonly List<Entry> history = new List<Entry>();
        readonly JavaScriptSerializer json = new JavaScriptSerializer { MaxJsonLength = 65536, RecursionLimit = 5 };
        Entry current = new Entry { Folder = "" };

        sealed class Entry
        {
            public string Folder { get; set; }
            public bool Previews { get; set; }
            public string Tag { get; set; }
            public long Published { get; set; }
            public string LayoutHash { get; set; }
        }

        internal string Folder { get { return current.Folder; } }
        internal bool Previews { get { return current.Previews; } }
        internal string InstalledTag { get { return current.Tag; } }

        internal bool IsOlder(Release release)
        {
            return InstalledTag != null && release != null && release.Published.UtcTicks < current.Published;
        }

        // Settings are editable. Reject network paths before probing for files.
        // Check each parent in order so a junction cannot lead us to a share.
        static string Local(string raw)
        {
            if (String.IsNullOrWhiteSpace(raw) || !Regex.IsMatch(raw, @"\A[A-Za-z]:[\\/]") ||
                raw.IndexOf(':', 2) >= 0 || raw.Length > 259) return "";
            try
            {
                string path = Path.GetFullPath(raw).TrimEnd('\\');
                if (path.Length < 4) return "";
                string part = path.Substring(0, 3);
                var type = new DriveInfo(part).DriveType;
                if (type != DriveType.Fixed && type != DriveType.Removable) return "";
                foreach (string name in path.Substring(3).Split('\\'))
                {
                    if (name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0) return "";
                    part = Path.Combine(part, name);
                    try
                    {
                        if ((File.GetAttributes(part) & FileAttributes.ReparsePoint) != 0) return "";
                    }
                    catch (FileNotFoundException) { break; }
                    catch (DirectoryNotFoundException) { break; }
                }
                return path;
            }
            catch (IOException) {}
            catch (UnauthorizedAccessException) {}
            catch (ArgumentException) {}
            catch (NotSupportedException) {}
            catch (System.Security.SecurityException) {}
            return "";
        }

        internal static bool Valid(string folder)
        {
            string root = Local(folder);
            return root.Length != 0 && File.Exists(Local(Path.Combine(root, "re3.exe"))) &&
                File.Exists(LayoutFile(root));
        }

        static string Family(string root)
        {
            string name = Path.GetFileName(root);
            string baseName = Regex.Replace(name, @"(?: - Updated(?: \([0-9]+\))?)+\z", "",
                RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
            return baseName.Length == 0 ? root : Path.Combine(Path.GetDirectoryName(root), baseName);
        }

        internal static string Destination(string folder)
        {
            string root = Local(folder);
            if (!Valid(root)) return "";
            string next = Family(root) + " - Updated";
            for (int i = 1; ; i++)
            {
                string path = Local(i == 1 ? next : next + " (" + i + ")");
                if (path.Length == 0 || (!File.Exists(path) && !Directory.Exists(path))) return path;
            }
        }

        // A manual replacement at the same path invalidates the remembered release.
        static string Fingerprint(string root)
        {
            using (var stream = File.OpenRead(LayoutFile(root)))
            using (var sha = SHA256.Create()) return Convert.ToBase64String(sha.ComputeHash(stream));
        }

        internal Preferences(string appFolder, string settingsFile)
        {
            file = Local(settingsFile);
            try
            {
                if (File.Exists(file) && new FileInfo(file).Length <= json.MaxJsonLength)
                {
                    var entries = json.Deserialize<Entry[]>(File.ReadAllText(file));
                    if (entries != null)
                        foreach (var item in entries.Where(e => e != null).Take(32))
                        {
                            item.Folder = Local(item.Folder);
                            if (item.Folder.Length != 0) history.Add(item);
                        }
                }
            }
            catch (IOException) {}
            catch (UnauthorizedAccessException) {}
            catch (ArgumentException) {}
            catch (InvalidOperationException) {}
            catch (FormatException) {}
            catch (OverflowException) {}

            string local = Valid(appFolder) ? Local(appFolder) : "";
            var last = history.FirstOrDefault(e => local == "" || Names.Equals(Family(e.Folder), Family(local)));
            if (last != null)
            {
                // A missing newer copy should never silently select an old save set.
                if (Valid(last.Folder)) Select(last, null);
                return;
            }
            string usual = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), @"Games\Race-n-Chase");
            current.Folder = local != "" ? local : Valid(usual) ? Local(usual) : "";
        }

        void Select(Entry entry, Release installed)
        {
            current = entry;
            if (installed == null && current.Tag == null) return;
            string hash = null;
            try { hash = Fingerprint(entry.Folder); }
            catch (IOException) {}
            catch (UnauthorizedAccessException) {}
            if (installed != null && hash != null)
            {
                entry.Tag = installed.Tag;
                entry.Published = installed.Published.UtcTicks;
                entry.LayoutHash = hash;
            }
            else if (hash == null || hash != entry.LayoutHash || String.IsNullOrWhiteSpace(entry.Tag) ||
                entry.Tag.Length > 120 || entry.Tag.Any(Char.IsControl) ||
                entry.Published <= 0 || entry.Published > DateTimeOffset.MaxValue.UtcTicks)
            {
                entry.Tag = entry.LayoutHash = null;
                entry.Published = 0;
            }
        }

        internal bool Save(string folder, bool previews, Release installed = null)
        {
            string root = Local(folder);
            if (!Valid(root)) return false;
            var entry = history.FirstOrDefault(e => Names.Equals(e.Folder, root)) ?? new Entry { Folder = root };
            entry.Previews = previews;
            Select(entry, installed);
            history.Remove(entry);
            history.Insert(0, entry);
            if (file.Length == 0 || Local(file) == "") return false;
            string temp = file + "." + Guid.NewGuid().ToString("N") + ".tmp";
            bool created = false;
            try
            {
                Directory.CreateDirectory(Path.GetDirectoryName(file));
                using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                {
                    created = true;
                    using (var writer = new StreamWriter(output, new UTF8Encoding(false)))
                        writer.Write(json.Serialize(history.Take(32).ToArray()));
                }
                if (File.Exists(file)) File.Replace(temp, file, null);
                else File.Move(temp, file);
                return true;
            }
            catch (IOException) {}
            catch (UnauthorizedAccessException) {}
            catch (InvalidOperationException) {}
            catch (System.Security.SecurityException) {}
            finally
            {
                if (created)
                    try { File.Delete(temp); }
                    catch (IOException) {}
                    catch (UnauthorizedAccessException) {}
            }
            return false;
        }
    }
}
