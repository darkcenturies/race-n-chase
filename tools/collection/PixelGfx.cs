using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;

namespace GtaCollection
{
    sealed class LaunchProfile
    {
        internal readonly HashSet<string> Mods;
        internal bool HasNewDropIns;
        internal byte[] ReviewedStart;

        internal LaunchProfile(HashSet<string> mods)
        {
            Mods = mods;
        }
    }

    static class PixelGfx
    {
        internal const string ModId = "pixelgfx";
        internal const string RuntimeFile = "gta-2k.ini";

        internal static string[] Settings(Mod provider)
        {
            if (provider == null) return null;
            var path = Path.Combine(Path.GetDirectoryName(provider.AssetRoot), "PixelGFX.ini");
            if (!File.Exists(path)) return null;
            var settings = File.ReadAllLines(path);
            var headers = settings.Select(line => line.Trim()).Where(line => line.StartsWith("[")).ToArray();
            if (headers.Length != 1 || !headers[0].Equals("[PixelGFX]", StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Expected one [PixelGFX] section in " + path);
            return settings;
        }

        internal static void Stage(string workingDirectory, bool enabled, string[] settings)
        {
            if (!enabled) return;
            var graphics = new[] { "[Graphics]", "PixelGFX=1", "" };
            File.WriteAllLines(Path.Combine(workingDirectory, RuntimeFile), graphics.Concat(settings ?? new string[0]));
        }

        internal static List<string> ApplySection(List<string> lines, string[] settings)
        {
            bool inside = false;
            var result = new List<string>();
            foreach (string line in lines)
            {
                if (line.TrimStart().StartsWith("[", StringComparison.Ordinal))
                    inside = line.Trim().Equals("[PixelGFX]", StringComparison.OrdinalIgnoreCase);
                if (!inside) result.Add(line);
            }
            result.AddRange(settings);
            return result;
        }

        // Only numeric controls are shared. Each game retains its own on/off switch.
        static readonly HashSet<string> Controls = new HashSet<string>(StringComparer.OrdinalIgnoreCase) {
            "betterSky", "clouds", "heightFog", "bloom", "sunShadows", "cloudsStyle", "cloudsVolumeLook",
            "cloudPaintedQuality", "cloudVolumeSAQuality", "cloudVolumeRealQuality", "bloomIntensity",
            "sunShadowStrength", "bloomThreshold", "bloomRadius", "skySunGlow", "heightFogDensity", "sunShadowSoftness"
        };

        static Dictionary<string, decimal> ReadControls(IEnumerable<string> lines)
        {
            var values = new Dictionary<string, decimal>(StringComparer.OrdinalIgnoreCase);
            bool inside = false;
            foreach (string raw in lines)
            {
                string line = raw.Trim();
                if (line.StartsWith("[")) inside = line.Equals("[PixelGFX]", StringComparison.OrdinalIgnoreCase);
                int equals = line.IndexOf('=');
                if (!inside || equals < 1) continue;
                string key = line.Substring(0, equals).Trim();
                decimal value;
                if (Controls.Contains(key) && decimal.TryParse(line.Substring(equals + 1), NumberStyles.Float,
                    CultureInfo.InvariantCulture, out value)) values[key] = value;
            }
            return values;
        }

        static string ControlLine(KeyValuePair<string, decimal> item)
        {
            return item.Key + "=" + item.Value.ToString(CultureInfo.InvariantCulture);
        }

        internal static void SaveControls(string scratch, Mod provider, string[] initial)
        {
            string marker = Path.Combine(scratch, "collection-pixel-edited");
            if (!File.Exists(marker) || initial == null) return;
            var original = ReadControls(initial);
            var changes = ReadControls(File.ReadLines(Path.Combine(scratch, RuntimeFile))).Where(item =>
                !original.ContainsKey(item.Key) || original[item.Key] != item.Value)
                .ToDictionary(item => item.Key, item => item.Value, StringComparer.OrdinalIgnoreCase);
            if (changes.Count == 0) return;

            // Merge only edited keys so another open game's unrelated changes survive.
            var path = Path.Combine(Path.GetDirectoryName(provider.AssetRoot), "PixelGFX.ini");
            using (var guard = new System.Threading.Mutex(false, @"Local\GTAForeverCollectionPixelGFX"))
            {
                try { guard.WaitOne(); }
                catch (System.Threading.AbandonedMutexException) { }
                try
                {
                    var current = Settings(provider);
                    if (current == null) return;
                    File.WriteAllLines(marker, current.Where(line => !changes.ContainsKey(line.Split('=')[0].Trim()))
                        .Concat(changes.Select(ControlLine)));
                    Collection.ReplaceFile(marker, path);
                }
                finally { guard.ReleaseMutex(); }
            }
        }

        internal static void StageModule(string modDirectory, string workingDirectory, bool nativeGta2000 = false)
        {
            string source = Path.Combine(modDirectory, "native", "PixelGFX.val");
            if (!File.Exists(source))
                throw new FileNotFoundException("The shared PixelGFX module lacks its native runtime file.", source);
            if ((File.GetAttributes(source) & FileAttributes.ReparsePoint) != 0 ||
                (File.GetAttributes(Path.GetDirectoryName(source)) & FileAttributes.ReparsePoint) != 0)
                throw new InvalidDataException("PixelGFX must use a regular module file inside its shared folder.");
            string destination = nativeGta2000 ? Path.Combine(workingDirectory, "modloader", "valkyrie-pixelgfx") :
                Path.Combine(workingDirectory, "native", "PixelGFX");
            Directory.CreateDirectory(destination);
            File.Copy(source, Path.Combine(destination, nativeGta2000 ? "gta2k-pixelgfx.val" : "PixelGFX.val"));
        }
    }
}
