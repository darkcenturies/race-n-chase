using System;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace RaceNChase.Updater
{
    // A build receipt is descriptive. It cannot grant an installer ownership
    // of files, declare an installation newer, or supply an executable path.
    internal sealed class DevelopmentBuild
    {
        internal const string Receipt = "userfiles/development.json";
        internal const string Prefix = "open-beta-win64-";
        public int Format { get; set; }
        public string Base { get; set; }
        public string Commit { get; set; }
        public string Inventory { get; set; }
        internal string Label { get { return Base.Substring(Prefix.Length) + " + " + Commit.Substring(0, 7); } }

        static DevelopmentBuild Read(string file)
        {
            const int limit = 1024;
            try
            {
                if (!File.Exists(file)) return null;
                using (var stream = File.OpenRead(UpdateEngine.Local(file)))
                using (var reader = new StreamReader(stream, new UTF8Encoding(false, true)))
                {
                    if (stream.Length > limit) return null;
                    var parser = new JavaScriptSerializer { MaxJsonLength = limit, RecursionLimit = 3 };
                    var build = parser.Deserialize<DevelopmentBuild>(reader.ReadToEnd());
                    return build != null && build.Format == 1 &&
                        Regex.IsMatch(build.Base ?? "", @"\Aopen-beta-win64-(?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){1,3}(?:-RC?[1-9][0-9]{0,5})?\z") &&
                        Regex.IsMatch(build.Commit ?? "", @"\A[0-9a-f]{40}\z") &&
                        Regex.IsMatch(build.Inventory ?? "", @"\A[0-9a-f]{64}\z") ? build : null;
                }
            }
            catch (IOException) {}
            catch (UnauthorizedAccessException) {}
            catch (ArgumentException) {}
            catch (InvalidOperationException) {}
            catch (FormatException) {}
            catch (OverflowException) {}
            return null;
        }

        internal static DevelopmentBuild Detect(string root, Release release)
        {
            var build = Read(Path.Combine(UpdateEngine.Local(root), Receipt));
            // An old receipt survives a normal upgrade as user data. It must
            // never suppress updates to a subsequently installed release.
            if (build == null || GitHubReleases.IsPublishedInventory(release, build.Inventory) ||
                !UpdateEngine.MatchesInventory(root, build.Inventory)) return null;
            return build;
        }

        internal bool Plan(Release release)
        {
            // Require a reviewed match for BOTH the source and the actual
            // installed inventory. A later publication time proves neither.
            release.BaseHash = null;
            release.Route = new Release.Patch[0];
            if (!GitHubReleases.SupersedesDevelopment(release, Base, Commit, Inventory)) return false;
            release.BaseHash = Inventory;
            return true;
        }
    }
}
