using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace GtaCollection
{
    // Global control beside rnc.exe. Comments keep the banner and notes.
    static class RaceControl
    {
        internal const string FileName = "race-n-chase.ini";
        internal const string LegacyName = "re3betamod.ini";

        internal static string PathBeside(string root)
        {
            return BetaAssets.CheckedPath(root, FileName);
        }

        internal static string Read(string root, string section, string key)
        {
            return ReadFile(Ensure(root), section, key);
        }

        static string ReadFile(string path, string section, string key)
        {
            bool inside = false;
            foreach (string raw in File.ReadAllLines(path))
            {
                string line = raw.Trim();
                if (line.StartsWith(";") || line.Length == 0) continue;
                if (line.StartsWith("["))
                {
                    inside = line.Equals("[" + section + "]", StringComparison.OrdinalIgnoreCase);
                    continue;
                }
                if (!inside) continue;
                int split = line.IndexOf('=');
                if (split <= 0) continue;
                if (line.Substring(0, split).Trim().Equals(key, StringComparison.OrdinalIgnoreCase))
                    return line.Substring(split + 1).Trim();
            }
            return null;
        }

        internal static void Write(string root, string section, string key, string value)
        {
            WriteFile(Ensure(root), section, key, value);
        }

        static void WriteFile(string path, string section, string key, string value)
        {
            var lines = File.ReadAllLines(path).ToList();
            int header = lines.FindIndex(line => line.Trim().Equals("[" + section + "]", StringComparison.OrdinalIgnoreCase));
            if (header < 0)
            {
                if (lines.Count > 0 && lines[lines.Count - 1].Trim().Length != 0) lines.Add("");
                lines.Add("[" + section + "]");
                header = lines.Count - 1;
            }
            int index = header + 1;
            while (index < lines.Count && !lines[index].TrimStart().StartsWith("["))
            {
                string line = lines[index].Trim();
                int split = line.IndexOf('=');
                if (split > 0 && line.Substring(0, split).Trim().Equals(key, StringComparison.OrdinalIgnoreCase))
                {
                    lines[index] = key + "=" + value;
                    Save(path, lines);
                    return;
                }
                index++;
            }
            lines.Insert(index, key + "=" + value);
            Save(path, lines);
        }

        internal static string Ensure(string root)
        {
            string path = PathBeside(root);
            string legacy = BetaAssets.CheckedPath(root, LegacyName);
            if (!File.Exists(path))
            {
                string text = DefaultText();
                string previous = ReadLegacyPath(legacy);
                if (!String.IsNullOrWhiteSpace(previous))
                    text = ReplaceValue(text, "Game", "DataPath", previous);
                File.WriteAllText(path, text, new UTF8Encoding(false));
            }
            else
            {
                string previous = ReadFile(path, "Game", "DataPath");
                if (String.IsNullOrWhiteSpace(previous))
                {
                    string migrated = ReadLegacyPath(legacy);
                    if (!String.IsNullOrWhiteSpace(migrated)) WriteFile(path, "Game", "DataPath", migrated);
                }
            }
            return path;
        }

        static string DefaultText()
        {
            string packaged = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, FileName);
            if (File.Exists(packaged)) return File.ReadAllText(packaged);
            const string game = "[Game]\r\nDataPath=\r\n";
#if RNC_STANDALONE
            return game + Collection.Launcher.SettingLines("Game") +
                "\r\n[Features]\r\n" + Collection.Launcher.SettingLines("Features") +
                "\r\n[Cutscenes]\r\n" + Collection.Launcher.SettingLines("Cutscenes");
#else
            return game;
#endif
        }

        static string ReadLegacyPath(string legacy)
        {
            if (!File.Exists(legacy)) return null;
            bool game = false;
            foreach (string raw in File.ReadAllLines(legacy))
            {
                string line = raw.Trim();
                if (line.StartsWith("[")) game = line.Equals("[Game]", StringComparison.OrdinalIgnoreCase);
                if (game && line.StartsWith("DataPath=", StringComparison.OrdinalIgnoreCase))
                    return line.Substring(9).Trim();
            }
            return null;
        }

        static string ReplaceValue(string text, string section, string key, string value)
        {
            var lines = text.Replace("\r\n", "\n").Split('\n').ToList();
            bool inside = false;
            for (int i = 0; i < lines.Count; i++)
            {
                string line = lines[i].Trim();
                if (line.StartsWith("[")) inside = line.Equals("[" + section + "]", StringComparison.OrdinalIgnoreCase);
                else if (inside && line.StartsWith(key + "=", StringComparison.OrdinalIgnoreCase))
                {
                    lines[i] = key + "=" + value;
                    break;
                }
            }
            return String.Join("\r\n", lines);
        }

        // This selection lasts only for the current process. The default has no preset.
        internal static string Preset { get; private set; }

        internal static void CheckName(string name)
        {
            // Preset names cross the command line to the child process.
            if (String.IsNullOrEmpty(name) || name.Length > 48 || name != name.Trim() ||
                !name.All(c => (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                               (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-'))
                throw new InvalidDataException("Use 1-48 letters A-Z, digits, spaces, - or _ for the preset name.");
        }

        internal static string Header(string name) { return "[Preset." + name + "]"; }

        // Settings follow the mod preset. Save slots still follow the mission variant.
        internal static string SettingsFile(string edition, string previous)
        {
            string classic = BetaAssets.CheckedPath(edition, "classic/re3.ini");
            string path = Preset == null ? classic :
                BetaAssets.CheckedPath(edition, "preset-" + Preset + "/re3.ini");
            if (!File.Exists(path))
            {
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                string seed = Preset != null && File.Exists(classic) ? classic : previous;
                if (File.Exists(seed)) File.Copy(seed, path);
            }
            return path;
        }

        internal static string Select(string root, string name)
        {
            CheckName(name);
            Preset = null;
            if (name.Equals("Story", StringComparison.OrdinalIgnoreCase)) return "--story";
            if (name.Equals("Demo", StringComparison.OrdinalIgnoreCase)) return "--demo";
            if (!name.Equals("Classic", StringComparison.OrdinalIgnoreCase))
            {
                var found = File.ReadAllLines(Ensure(root)).Select(s => s.Trim())
                    .Where(s => s.Equals(Header(name), StringComparison.OrdinalIgnoreCase)).ToList();
                if (found.Count != 1)
                    throw new InvalidDataException("Expected exactly one " + Header(name) + " in " + FileName);
                Preset = name;
            }
            return "--stock";
        }

        // Import a pre-preset installation once. Thereafter the package INI
        // is authoritative, even if an older cache is still present.
        internal static void ImportBeta(string root, string legacy)
        {
            string path = Ensure(root);
            var lines = File.ReadAllLines(path).ToList();
            if (lines.Any(l => l.Trim().Equals("[OpenBeta.Beta.IncludeMods]", StringComparison.OrdinalIgnoreCase))) return;
            if (lines.Any(l => l.TrimStart().StartsWith("[OpenBeta.Beta.", StringComparison.OrdinalIgnoreCase)))
                throw new InvalidDataException("Missing [OpenBeta.Beta.IncludeMods] in " + FileName);
            string source = BetaAssets.CheckedPath(root, "engine/Beta-defaults.ini");
            if (File.Exists(legacy))
            {
                string hash = FirstLaunch.Hash(legacy);
                if (hash != "9b8aa2772cee02611dbc1cedecc169d65ab3942b5d096d7e5102cda921a7c4c1" &&
                    hash != "1f7b14159bbc361920225f9f023744b9d61c884ac959ce8b93f9ba7c4962d226")
                    source = legacy;
            }
            lines.Add("");
            foreach (string row in File.ReadAllLines(source))
            {
                string key = row.Trim();
                if (key.StartsWith("[") && !key.StartsWith("[Profiles.", StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("Unexpected legacy Beta section " + key);
                lines.Add(key.StartsWith("[Profiles.", StringComparison.OrdinalIgnoreCase)
                    ? "[OpenBeta." + key.Substring(10) : row);
            }
            Save(path, lines);
        }

        internal static void Save(string path, List<string> lines)
        {
            string pending = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try
            {
                File.WriteAllLines(pending, lines, new UTF8Encoding(false));
                if (File.Exists(path)) File.Replace(pending, path, null);
                else File.Move(pending, path);
            }
            finally { if (File.Exists(pending)) File.Delete(pending); }
        }
    }
}
