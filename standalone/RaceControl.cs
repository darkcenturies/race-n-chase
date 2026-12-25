using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace GtaCollection
{
    // Global control beside re3.exe. Comments keep the banner and notes.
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
            string path = Ensure(root);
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
                    if (!String.IsNullOrWhiteSpace(migrated)) Write(root, "Game", "DataPath", migrated);
                }
            }
            return path;
        }

        static string DefaultText()
        {
            string packaged = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, FileName);
            if (File.Exists(packaged)) return File.ReadAllText(packaged);
            return
                "; Race'n'Chase\r\n" +
                "\r\n[Game]\r\nDataPath=\r\n\r\n[Features]\r\n" +
                "HealthRegenerationUpToHalf=1\r\nEnableDistantLights=1\r\n\r\n" +
                "[Cutscenes]\r\nBlur=1\r\nStopMotion=0\r\n";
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

        static void Save(string path, List<string> lines)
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
