using System;
using System.Collections.Generic;
using System.IO;

namespace GtaCollection
{
    // Import game data once. Never copy a retail player, plugins or user profiles.
    internal static class RetailData
    {
        static readonly string[] Folders = {
            "anim", "audio", "data", "flight-cabin", "models", "movies", "skins", "TEXT", "txd"
        };
        static readonly HashSet<string> Types = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            ".bmp", ".cfg", ".col", ".dat", ".dff", ".dir", ".gxt", ".ide", ".ifp", ".img",
            ".ipl", ".mp3", ".mpg", ".raw", ".scm", ".sdt", ".txd", ".wav", ".zon"
        };

        static void CopyFolder(string source, string destination)
        {
            if ((File.GetAttributes(source) & FileAttributes.ReparsePoint) != 0)
                throw new InvalidDataException("Linked game folder " + source);
            foreach (string file in Directory.EnumerateFiles(source))
            {
                string name = Path.GetFileName(file);
                if (!Types.Contains(Path.GetExtension(name)) ||
                    name.Equals("txd.img", StringComparison.OrdinalIgnoreCase) ||
                    name.Equals("txd.dir", StringComparison.OrdinalIgnoreCase)) continue;
                string input = BetaAssets.CheckedPath(source, name);
                Directory.CreateDirectory(destination);
                using (var from = File.OpenRead(input))
                using (var to = File.Open(Path.Combine(destination, name), FileMode.CreateNew, FileAccess.Write))
                    from.CopyTo(to);
            }
            foreach (string folder in Directory.EnumerateDirectories(source))
                CopyFolder(folder, Path.Combine(destination, Path.GetFileName(folder)));
        }

        internal static string Import(string root, string source)
        {
            string installed = BetaAssets.CheckedPath(root, "GTA III");
            if (Directory.Exists(installed))
            {
                BetaAssets.ValidateImport(installed);
                return installed;
            }
            source = Path.GetFullPath(source);
            string target = Path.GetFullPath(root).TrimEnd('\\') + "\\";
            string original = source.TrimEnd('\\') + "\\";
            if (target.StartsWith(original, StringComparison.OrdinalIgnoreCase) ||
                original.StartsWith(target, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Extract Race'n'Chase separately from your original GTA III folder.");
            BetaAssets.ValidateImport(source);
            string pending = Path.Combine(target, "GTA III.import-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(pending);
            try
            {
                foreach (string folder in Folders)
                {
                    string path = BetaAssets.CheckedPath(source, folder);
                    if (Directory.Exists(path)) CopyFolder(path, Path.Combine(pending, folder));
                }
                BetaAssets.ValidateImport(pending);
                Directory.Move(pending, installed);
                return installed;
            }
            finally
            {
                if (Directory.Exists(pending)) Directory.Delete(pending, true);
            }
        }
    }
}
