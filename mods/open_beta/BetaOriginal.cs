using System;
using System.IO;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace GtaCollection
{
#if RNC_STANDALONE
    public static partial class Collection
    {
        internal static bool VerifiedImport(string path)
        {
            if (Under(path, Root) || Under(Root, path)) return false;
            // Only reuse a completed output check for this exact source root.
            // Old packages and separate Collection imports retain their checks.
            if (BetaAssets.VerifiedOutputs(path)) return true;
            int row = TrustedOriginal("re3");
            for (int i = 0; i < CoreFiles.Length; ++i)
                if (!BetaAssets.ValidatedSource(path, CoreFiles[i].Replace('\\', '/'), KnownBase[row, i + 1].ToLowerInvariant()))
                    return false;
            return true;
        }
    }
#endif

    // One read-only source for both desktop Betas. Leave the other editions'
    // import and the standalone distribution independent.
    internal static class BetaOriginal
    {
        static readonly string FileName = Path.Combine(Collection.Root, "profiles", "GTA III.path");

        internal static bool UsePath(string source, string imported)
        {
            return File.Exists(FileName) || Directory.Exists(source) || !Directory.Exists(imported);
        }

        internal static string Original { get; private set; }

        static void Validate(string path)
        {
#if RNC_STANDALONE
            if (Collection.VerifiedImport(path)) return;
#endif
            Collection.ValidateOriginal("re3", path);
        }

        internal static Task<string> CheckSaved()
        {
            if (!File.Exists(FileName)) return null;
            string saved = File.ReadAllText(FileName).Trim();
            if (!Path.IsPathRooted(saved) || !Directory.Exists(saved)) return null;
            string path = new DirectoryInfo(saved).FullName;
            return Task.Run(() => {
                Validate(path);
                return path;
            });
        }

        internal static void UseChecked(Task<string> check)
        {
            Original = check.GetAwaiter().GetResult();
        }

        internal static bool SelectOriginal(string source, bool unattended)
        {
            string file = FileName;
            if (source == null && File.Exists(file))
            {
                string saved = File.ReadAllText(file).Trim();
                if (Path.IsPathRooted(saved) && Directory.Exists(saved))
                    source = saved;
            }
            if (source == null)
            {
                if (unattended) throw new InvalidOperationException("Select classic GTA III with --base-game.");
                using (var folder = new FolderBrowserDialog())
                {
                    folder.Description = "Select the original classic GTA III folder for both Betas.";
                    folder.ShowNewFolderButton = false;
                    if (folder.ShowDialog() != DialogResult.OK) return false;
                    source = folder.SelectedPath;
                }
            }
            string path = new DirectoryInfo(source).FullName;
            Validate(path);
            if (!File.Exists(file) || !String.Equals(path, File.ReadAllText(file).Trim(), StringComparison.OrdinalIgnoreCase))
            {
                Directory.CreateDirectory(Path.GetDirectoryName(file));
                string temp = file + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try
                {
                    File.WriteAllText(temp, path + Environment.NewLine, new UTF8Encoding(false));
                    if (File.Exists(file)) File.Replace(temp, file, null);
                    else File.Move(temp, file);
                }
                finally { File.Delete(temp); }
            }
            Original = path;
            return true;
        }

    }
}
