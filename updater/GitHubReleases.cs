using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Web.Script.Serialization;

namespace RaceNChase.Updater
{
    public sealed class Release
    {
        public string Tag { get; internal set; }
        public string Page { get; internal set; }
        public DateTimeOffset Published { get; internal set; }
        public long Size { get { return Files.Last().size; } }
        public string Zip { get { return Files.Last().name; } }
        public bool Preview { get; internal set; }
        internal bool CandidateAvailable;
        internal bool Private;
        internal string ManifestHash;
        internal GitHubReleases.Asset[] Files;
        internal GitHubReleases.Asset Updater;
        internal Version UpdaterVersion;
        internal sealed class Patch
        {
            internal GitHubReleases.Asset File;
            internal string From, To, Versions;
            internal bool DirectRecovery, Cumulative;
        }
        internal readonly List<Patch> Available = new List<Patch>();
        internal readonly Dictionary<string,string> Known = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        internal readonly Dictionary<string,string> Development = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        internal bool InstalledNewer;
        internal Patch[] Route = new Patch[0];
        internal string BaseHash, Notes;
        internal long DownloadSize { get { return Route.Length == 0 ? Size : Route.Sum(p => p.File.size); } }
        internal Release() {}
    }

    public static class GitHubReleases
    {
        public const string Repo = "darkcenturies/race-n-chase";
        const string Route = "/repos/" + Repo + "/releases";
        const string Api = "https://api.github.com";
        const string StableTag = "open-beta-win64-";
        const string Number = @"(?:0|[1-9][0-9]{0,5})";
        const string BaseLabel = Number + @"(?:\." + Number + @"){1,3}";
        const string StableLabel = BaseLabel + @"(?:-R[1-9][0-9]{0,5})?";
        const string CandidateLabel = BaseLabel + @"-RC[1-9][0-9]{0,5}";
        const string VersionLabel = BaseLabel + @"(?:-RC?[1-9][0-9]{0,5})?";
        static readonly Regex CandidateTag = new Regex(@"\A" + StableTag + CandidateLabel + @"\z");
        const string Prefix = "Race-n-Chase-Open-Beta-Win64";
        const int Limit = 16 * 1024 * 1024;
        const string Login = "This release feed needs access. Sign in with GitHub CLI (gh auth login) using an account that can read " + Repo + ".";
        static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        static readonly Regex Bundle = new Regex(@"\A" + Prefix + @"(?:-[a-zA-Z0-9][a-zA-Z0-9._-]{0,60})?\.zip\z", RegexOptions.IgnoreCase);
        // A cumulative ZIP has one declaration for each supported starting inventory.
        // Older releases identify the starting version in the filename instead.
        static readonly Regex PatchLine = new Regex(
            @"(?m)^(?:(?<file>Patch-Race-n-Chase-(?<start>" + VersionLabel + ")-(?<end>" + VersionLabel + @")\.zip):" +
            @"|(?<file>Update-Race-n-Chase-(?<end>" + VersionLabel + @")\.zip): (?<start>" + VersionLabel + @"))" +
            @" (?<source>[0-9a-f]{64}) (?<target>[0-9a-f]{64})\r?$");
        static readonly Regex RemovalList = new Regex(@"\ARemove-" + VersionLabel + @"\.txt\z");

        internal sealed class Asset
        {
            public long id { get; set; }
            public string name { get; set; }
            public string state { get; set; }
            public long size { get; set; }
            public string url { get; set; }
            public string digest { get; set; }
        }

        sealed class Item
        {
            public bool? draft { get; set; }
            public bool? prerelease { get; set; }
            public string body { get; set; }
            public string tag_name { get; set; }
            public string published_at { get; set; }
            public Asset[] assets { get; set; }
        }

        static string PathFor(long id) { return Route + "/assets/" + id.ToString(CultureInfo.InvariantCulture); }

        static Item[] Parse(string json)
        {
            var parser = new JavaScriptSerializer { MaxJsonLength = Limit, RecursionLimit = 32 };
            var list = parser.Deserialize<Item[]>(json);
            if (list == null) throw new InvalidDataException("Unable to read GitHub Releases.");
            return list;
        }

        public static Release Select(string json, bool includePreviews)
        {
            return Choose(Parse(json), includePreviews);
        }

        // Retain reviewed package inventories even if a release later leaves the feed.
        // A patch declaration alone must never authorize deleting local files.
        static readonly Dictionary<string, string> ReleaseInventories = new Dictionary<string, string>
        {
            { "1.0",    "edefabcd9ac10439c3060c6751dafb8838b2c3b45951a73241b2e2fe1dbd217d" },
            { "1.0-R2", "13340952a1ad4cab2343e38ef1cfd917b2b3c556bde095b06447402bd3667a4e" },
            { "1.0-R3", "167c1473f0fdc74d02c8aaabcf2482aedd5830f47bf8a4de7cea9ba56eb00e95" },
            { "1.0-R4", "9b8e7bbe7021c4883f4cf16ccfdd040ddee02d66fcf3c0962dc7153aa5cdd5dc" },
            { "1.0-R5", "64c53b44e50d43f7daa5fbcefe6249f47f946bccf3a7195c9df7b20cacd971fe" },
            { "1.0-R6", "4a4d5a178538e2ad811110f0a962d09182e06af9d9d6d0100fd193256668d407" },
            { "1.0-R7", "83ece4155fedda5473b1c08766e929d53aa3b7b22d904b5ef43e2657a5333387" },
            { "1.0-R8", "77f73c314cb346c43adefebf07dfb8ba81778ed35b3c9839d77130a61dfea1cc" },
            { "1.0-R9", "7d8b722395be9c35b8f46e61e3a2550ad5dae8b5d87a7514007df993830b4a78" },
            { "1.1-RC1", "6baf70a224e3c3952b6a7ea69043276ebfa6c4e2725abf1e046feab8c1e8de0e" },
            { "1.1", "785156871374fbe34584e8f66c4115dd8b1e278c3361c495e2b9ec008f0ed2fc" }
        };

        static bool WithdrawnBase(string version, string digest)
        {
            string expected;
            return ReleaseInventories.TryGetValue(version, out expected) && Names.Equals(digest, expected);
        }

        internal static bool IsPublishedInventory(Release release, string digest)
        {
            return digest != null && (ReleaseInventories.Values.Contains(digest, Names) ||
                (release != null && (Names.Equals(digest, release.ManifestHash) || release.Known.ContainsKey(digest))));
        }

        static string InventoryTag(Release release, string digest)
        {
            string reviewed = ReleaseInventories.FirstOrDefault(p => Names.Equals(p.Value, digest)).Key;
            if (reviewed != null) reviewed = StableTag + reviewed;
            string listed;
            if (!release.Known.TryGetValue(digest, out listed)) return reviewed;
            return reviewed == null || reviewed == listed ? listed : null;
        }

        // Compare the release line, then candidate/final, then revision.
        // 1.0-R9 < 1.1-RC1 < 1.1-RC2 < 1.1 == 1.1-R1 < 1.1-R2.
        static int[] VersionParts(string tag, string prefix)
        {
            if (tag == null || !tag.StartsWith(prefix, StringComparison.Ordinal)) return null;
            string label = tag.Substring(prefix.Length);
            bool candidate = CandidateTag.IsMatch(tag);
            if (!candidate && !Regex.IsMatch(label, @"\A" + StableLabel + @"\z")) return null;
            string[] parts = label.Split('-'), numbers = parts[0].Split('.');
            int[] value = { 0, 0, 0, 0, candidate ? 0 : 1, 1 };
            for (int i = 0; i < numbers.Length; ++i)
                value[i] = int.Parse(numbers[i], CultureInfo.InvariantCulture);
            if (parts.Length == 2) value[5] = int.Parse(parts[1].Substring(candidate ? 2 : 1), CultureInfo.InvariantCulture);
            return value;
        }

        static int? Compare(string targetTag, string installedTag, string prefix)
        {
            int[] source = VersionParts(installedTag, prefix), target = VersionParts(targetTag, prefix);
            if (source == null || target == null) return null;
            for (int i = 0; i < target.Length; ++i)
                if (target[i] != source[i]) return target[i].CompareTo(source[i]);
            return 0;
        }

        internal static bool IsNewerStable(Release release, string installedTag)
        {
            return release != null && !release.Preview && Compare(release.Tag, installedTag, StableTag) > 0;
        }

        // A release can be listed or withdrawn. Its publication date alone
        // gives no ordering guarantee, and its digest still needs local verification.
        internal static int? CompareInventory(Release release, string digest)
        {
            if (release.ManifestHash == null || InventoryTag(release, release.ManifestHash) != release.Tag ||
                release.Preview != CandidateTag.IsMatch(release.Tag ?? ""))
                return null;
            string source = InventoryTag(release, digest);
            // Legacy numeric v-tags may upgrade only within their own family.
            return Compare(release.Tag, source, StableTag) ?? Compare(release.Tag, source, "v");
        }

        internal static bool SupersedesDevelopment(Release release, string baseTag, string commit, string digest)
        {
            string approved;
            return IsNewerStable(release, baseTag) &&
                Regex.IsMatch(commit ?? "", @"\A[0-9a-f]{40}\z") &&
                Regex.IsMatch(digest ?? "", @"\A[0-9a-f]{64}\z") &&
                Regex.IsMatch(release.ManifestHash ?? "", @"\A[0-9a-fA-F]{64}\z") &&
                !Names.Equals(release.ManifestHash, digest) && InventoryTag(release, release.ManifestHash) == release.Tag &&
                release.Development.TryGetValue(digest, out approved) && approved == commit;
        }

        static Release Choose(IEnumerable<Item> items, bool previews)
        {
            var listed = items.Where(i => i.draft == false && i.prerelease.HasValue &&
                (i.prerelease.Value ? CandidateTag.IsMatch(i.tag_name ?? "") :
                    (i.tag_name ?? "").IndexOf("-RC", StringComparison.OrdinalIgnoreCase) < 0)
                && i.published_at != null && i.assets != null && i.assets.Any(a => a.name != null &&
                    a.name.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase) &&
                    (a.name.EndsWith(".zip", StringComparison.OrdinalIgnoreCase) || a.name.EndsWith(".zip.sha256", StringComparison.OrdinalIgnoreCase)
                     || a.name.EndsWith(".manifest.json", StringComparison.OrdinalIgnoreCase))))
                .OrderByDescending(i => DateTimeOffset.Parse(i.published_at, CultureInfo.InvariantCulture)).ToArray();
            var stable = listed.FirstOrDefault(i => !i.prerelease.Value);
            var candidate = listed.FirstOrDefault(i => i.prerelease.Value &&
                (stable == null || Compare(i.tag_name, stable.tag_name, StableTag) > 0));
            var item = previews && candidate != null ? candidate : stable;
            if (item == null) return null;
            if (String.IsNullOrWhiteSpace(item.tag_name) || item.tag_name.Length > 120 || item.tag_name.Any(Char.IsControl))
                throw new InvalidDataException("Invalid GitHub release tag.");
            var packages = item.assets.Where(a => a.name != null && Bundle.IsMatch(a.name)).ToArray();
            if (packages.Length != 1) throw new InvalidDataException("The latest release needs one matching Windows x64 package.");
            string zip = packages[0].name;
            string[] names = { zip + ".sha256", Path.ChangeExtension(zip, ".manifest.json"), zip };
            long[] limits = { 2048, Limit, 8L << 30 };
            var files = new List<Asset>();
            string manifestHash = null;
            bool embedded = !item.assets.Any(a => a.name != null && a.name.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase)
                && (a.name.EndsWith(".manifest.json", StringComparison.OrdinalIgnoreCase) || a.name.EndsWith(".zip.sha256", StringComparison.OrdinalIgnoreCase)));
            if (item.prerelease.Value && (!embedded || packages[0].url != Api + PathFor(packages[0].id) ||
                item.assets.Count(a => a.id == packages[0].id) != 1))
                throw new InvalidDataException("A release candidate requires a verified GitHub package.");
            if (embedded)
            {
                var lines = Regex.Matches(item.body ?? "", @"(?im)^Manifest SHA-256: ([0-9a-f]{64})\r?$");
                if (lines.Count != 1 || !Regex.IsMatch(packages[0].digest ?? "", @"\Asha256:[0-9a-fA-F]{64}\z"))
                    throw new InvalidDataException("The release needs a manifest hash and GitHub ZIP digest.");
                manifestHash = lines[0].Groups[1].Value;
            }
            for (int i = embedded ? 2 : 0; i < names.Length; i++)
            {
                var matches = item.assets.Where(a => Names.Equals(a.name, names[i])).ToList();
                if (matches.Count != 1) throw new InvalidDataException("GitHub release is incomplete. Check " + names[i] + ".");
                var asset = matches[0];
                if (asset.id <= 0 || asset.state != "uploaded" || asset.size <= 0 || asset.size > limits[i] ||
                    files.Any(f => f.id == asset.id) || (asset.url != null && asset.url != Api + PathFor(asset.id)))
                    throw new InvalidDataException("The GitHub release has invalid or unfinished assets.");
                files.Add(asset);
            }
            var result = new Release { Tag = item.tag_name, Preview = item.prerelease.Value, Files = files.ToArray(), ManifestHash = manifestHash,
                CandidateAvailable = candidate != null,
                Published = DateTimeOffset.Parse(item.published_at, CultureInfo.InvariantCulture),
                Page = "https://github.com/" + Repo + "/releases/tag/" + Uri.EscapeDataString(item.tag_name) };
            if (embedded)
            {
                var note = Regex.Match(item.body ?? "", @"(?m)^Patch notes: ([^\r\n]{1,60})\r?$");
                if (note.Success) result.Notes = note.Groups[1].Value;
                // A development transition authorizes exactly one commit per
                // digest in this release. It never establishes a stable base.
                foreach (Match m in Regex.Matches(item.body ?? "",
                    @"(?m)^Supersedes development: ([0-9a-f]{40}) ([0-9a-f]{64})\r?$"))
                {
                    string digest = m.Groups[2].Value;
                    result.Development[digest] = result.Development.ContainsKey(digest) ? null : m.Groups[1].Value;
                }
                foreach (var row in listed)
                {
                    var hashes = Regex.Matches(row.body ?? "", @"(?im)^Manifest SHA-256: ([0-9a-f]{64})\r?$");
                    if (hashes.Count != 1 || row.assets.Count(a => a.name != null && Bundle.IsMatch(a.name) &&
                        a.state == "uploaded" && a.id > 0 && a.size > 0) != 1) continue;
                    string hash = hashes[0].Groups[1].Value;
                    string previous;
                    result.Known[hash] = result.Known.TryGetValue(hash, out previous) && previous != row.tag_name
                        ? null : row.tag_name;
                    // Stable users may already have an RC installed. Recognize its
                    // inventory for ordering, but never route through its patches.
                    if (row.prerelease.Value && !result.Preview) continue;
                    var lines = PatchLine.Matches(row.body).Cast<Match>().ToArray();
                    var sources = lines.ToLookup(m => m.Groups["file"].Value + ":" + m.Groups["source"].Value);
                    var versions = lines.ToLookup(m => m.Groups["file"].Value + ":" + m.Groups["start"].Value);
                    foreach (Match m in lines)
                    {
                        string name = m.Groups["file"].Value, start = m.Groups["start"].Value, end = m.Groups["end"].Value;
                        string source = m.Groups["source"].Value;
                        bool cumulative = name.StartsWith("Update-", StringComparison.Ordinal);
                        if ((cumulative && row.tag_name != "open-beta-win64-" + end) ||
                            versions[name + ":" + start].Count() != 1 || sources[name + ":" + source].Count() != 1 ||
                            !Names.Equals(m.Groups["target"].Value, hash) || Names.Equals(source, hash)) continue;
                        var matches = row.assets.Where(f => f.name == name).ToArray();
                        if (matches.Length != 1) continue;
                        var a = matches[0];
                        if (a == null || a.id <= 0 || a.state != "uploaded" || a.size <= 0 || a.size >= result.Size ||
                            row.assets.Count(f => f.id == a.id) != 1 ||
                            !Regex.IsMatch(a.digest ?? "", @"\Asha256:[0-9a-fA-F]{64}\z") ||
                            (a.url != null && a.url != Api + PathFor(a.id))) continue;
                        result.Available.Add(new Release.Patch {File=a, From=source, To=hash, Cumulative=cumulative,
                            DirectRecovery = row == item && !result.Preview && result.Tag == "open-beta-win64-" + end &&
                                WithdrawnBase(start, source), Versions=start + " → " + end});
                    }
                }
            }
            // The updater is a separate, versioned asset. Older releases omit it.
            // Ambiguous metadata must never authorize running a download.
            var versionsFound = Regex.Matches(item.body ?? "", @"(?im)^Updater version: ([^\r\n]*)\r?$");
            var installers = item.assets.Where(a => a.name == "Race-n-Chase-Updater.exe").ToArray();
            if (!result.Preview && Regex.IsMatch(result.Tag, @"\Aopen-beta-win64-" + StableLabel + @"\z") &&
                versionsFound.Count == 1 && installers.Length == 1)
            {
                Version version;
                var text = versionsFound[0].Groups[1].Value;
                var asset = installers[0];
                if (Version.TryParse(text, out version) && version.Revision >= 0 && version.ToString() == text &&
                    asset.id > 0 && item.assets.Count(a => a.id == asset.id) == 1 && asset.state == "uploaded" &&
                    asset.size > 0 && asset.size <= Limit && asset.url == Api + PathFor(asset.id) &&
                    Regex.IsMatch(asset.digest ?? "", @"\Asha256:[0-9a-fA-F]{64}\z"))
                {
                    result.Updater = asset;
                    result.UpdaterVersion = version;
                }
            }
            return result;
        }

        internal static void DownloadUpdater(Release release, string emptyFolder, Action<string,int> progress)
        {
            if (release.Updater == null) throw new InvalidDataException("No verified updater is available.");
            Transfer(release, new[] { release.Updater }, emptyFolder, progress, (id, output) =>
                Read(PathFor(id), release.Private, true, body => body.CopyTo(output, 131072)));
        }

        // Public players need no CLI. For a private repository the CLI owns
        // authentication and streams the response. No access token enters the app.
        static void Read(string path, bool cli, bool binary, Action<Stream> receive)
        {
            string accept = binary ? "application/octet-stream" : "application/vnd.github+json";
            if (!cli)
            {
                var request = (HttpWebRequest)WebRequest.Create(Api + path);
                request.UserAgent = "Race-n-Chase-Updater";
                request.Accept = accept;
                request.Timeout = 30000;
                request.ReadWriteTimeout = 60000;
                request.MaximumAutomaticRedirections = 5;
                request.CachePolicy = new System.Net.Cache.RequestCachePolicy(System.Net.Cache.RequestCacheLevel.NoCacheNoStore);
                using (var response = (HttpWebResponse)request.GetResponse())
                {
                    if (response.StatusCode != HttpStatusCode.OK || response.ResponseUri.Scheme != Uri.UriSchemeHttps)
                        throw new IOException("Unexpected GitHub response.");
                    using (var body = response.GetResponseStream()) receive(body);
                }
                return;
            }

            var gh = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), @"GitHub CLI\gh.exe");
            if (!File.Exists(gh)) throw new IOException(Login);
            // path consists only of a fixed route and locally formatted integers.
            var start = new ProcessStartInfo(gh, "api --hostname github.com --method GET -H Accept:" + accept + " " + path) {
                UseShellExecute = false, CreateNoWindow = true, WindowStyle = ProcessWindowStyle.Hidden,
                RedirectStandardOutput = true, RedirectStandardError = true, WorkingDirectory = Environment.SystemDirectory
            };
            start.EnvironmentVariables["GH_PROMPT_DISABLED"] = "1";
            start.EnvironmentVariables["GH_NO_UPDATE_NOTIFIER"] = "1";
            using (var child = Process.Start(start))
            using (var timeout = new Timer(delegate {
                try { if (!child.HasExited) child.Kill(); } catch (InvalidOperationException) {}
            }, null, binary ? 1800000 : 45000, Timeout.Infinite))
            {
                try
                {
                    child.BeginErrorReadLine();
                    receive(child.StandardOutput.BaseStream);
                    child.WaitForExit();
                    if (child.ExitCode != 0) throw new IOException(binary ? "GitHub could not deliver this release. Check your connection and account access." : Login);
                }
                finally { if (!child.HasExited) child.Kill(); }
            }
        }

        static Item[] Page(int page, bool cli)
        {
            string route = Route + "?per_page=100&page=" + page.ToString(CultureInfo.InvariantCulture);
            using (var data = new MemoryStream())
            {
                Read(route, cli, false, body => {
                    var buffer = new byte[32768];
                    int n;
                    while ((n = body.Read(buffer, 0, buffer.Length)) > 0)
                    {
                        if (data.Length + n > Limit) throw new InvalidDataException("Release list too large.");
                        data.Write(buffer, 0, n);
                    }
                });
                return Parse(new UTF8Encoding(false, true).GetString(data.ToArray()));
            }
        }

        public static Release Find(bool includePreviews)
        {
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
            bool cli = false;
            var items = new List<Item>();
            for (int page = 1; page <= 10; page++)
            {
                Item[] batch;
                try { batch = Page(page, cli); }
                catch (WebException e)
                {
                    var response = e.Response as HttpWebResponse;
                    if (response == null) throw;
                    using (response)
                    {
                        if (response.StatusCode != HttpStatusCode.NotFound && response.StatusCode != HttpStatusCode.Forbidden &&
                            response.StatusCode != HttpStatusCode.Unauthorized) throw;
                    }
                    cli = true;
                    batch = Page(page, true);
                }
                items.AddRange(batch);
                if (batch.Length < 100) break;
            }
            var release = Choose(items, includePreviews);
            if (release != null) release.Private = cli;
            return release;
        }

        // Find the least expensive verified route. Never infer compatibility from a version label.
        internal static void PlanUpdate(Release release, string installed)
        {
            release.Route = new Release.Patch[0];
            release.BaseHash = null;
            release.InstalledNewer = false;
            string path = Path.Combine(installed, UpdateEngine.Inventory);
            if (release.ManifestHash == null || !File.Exists(path)) return;
            string start = UpdateEngine.Digest(path);
            if (Names.Equals(start, release.ManifestHash)) return;
            int? order = CompareInventory(release, start);
            if (!order.HasValue || order == 0) return;
            // Verify ownership independently of how the update will be downloaded.
            if (!UpdateEngine.MatchesInventory(installed, start)) return;
            if (order < 0) { release.InstalledNewer = true; return; }
            release.BaseHash = start;
            if (!release.Known.ContainsKey(start))
            {
                // No chain through withdrawn releases. Fall back to the full ZIP in place.
                var direct = release.Available.Where(p => p.DirectRecovery && Names.Equals(p.From, start)).ToArray();
                if (direct.Length == 1) release.Route = direct;
                return;
            }
            var routes = new Dictionary<string,Release.Patch[]>(Names) { { start, release.Route } };
            var pending = new HashSet<string>(Names) { start };
            while (pending.Count != 0)
            {
                string key = pending.OrderBy(k => routes[k].Sum(p => p.File.size)).First();
                pending.Remove(key);
                var route = routes[key];
                if (Names.Equals(key, release.ManifestHash)) { release.Route = route; return; }
                if (route.Length >= 32) continue;
                foreach (var next in release.Available.Where(p => Names.Equals(p.From, key)))
                {
                    long size = route.Sum(p => p.File.size) + next.File.size;
                    if (size >= release.Size || route.Any(p => Names.Equals(p.File.name, next.File.name)) ||
                        (routes.ContainsKey(next.To) && routes[next.To].Sum(p => p.File.size) <= size)) continue;
                    routes[next.To] = route.Concat(new[] {next}).ToArray();
                    pending.Add(next.To);
                }
            }
        }

        static bool Template(string name)
        {
            return Names.Equals(name, UpdateEngine.Control) || Names.Equals(name, UpdateEngine.Dynamics) ||
                   name.EndsWith(".lnk", StringComparison.OrdinalIgnoreCase);
        }

        static string PayloadPath(string name)
        {
            // Manual instructions are never commands for the installer. Only the
            // verified source and target inventories determine retired paths.
            if (name == "Instructions.txt" || RemovalList.IsMatch(name)) return null;
            bool defaults = name.StartsWith("Defaults/", StringComparison.Ordinal);
            if (!defaults && !name.StartsWith("Files/", StringComparison.Ordinal))
                throw new InvalidDataException("Unexpected update entry: " + name);
            string key = UpdateEngine.Relative(name.Substring(defaults ? "Defaults/".Length : "Files/".Length));
            if (key.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("Executable updates require the full package.");
            if (defaults != Template(key)) throw new InvalidDataException("Misplaced update entry: " + name);
            return key;
        }

        // Recreate a complete local package for the existing installer. Only the last
        // inventory decides which files survive; never write a ZIP path into the game.
        internal static void Prepare(Release release, string installed, string folder,
            Action<string,int> progress, Action<long,Stream> fetch)
        {
            if (release.Route.Length == 0) { Download(release, folder, progress, fetch); return; }
            Transfer(release, release.Route.Select(p => p.File).ToArray(), folder,
                (text, value) => progress(text, value * 7 / 10), fetch);
            string output = Path.Combine(folder, release.Zip);
            string manifest = Path.ChangeExtension(output, ".manifest.json");
            var parts = new List<ZipArchive>();
            var entries = new Dictionary<string,ZipArchiveEntry>(Names);
            try
            {
                foreach (var step in release.Route)
                {
                    var part = ZipFile.OpenRead(UpdateEngine.Local(Path.Combine(folder, step.File.name)));
                    parts.Add(part);
                    var keys = new HashSet<string>(Names);
                    foreach (var e in part.Entries)
                    {
                        if (!keys.Add(e.FullName) || keys.Count > 50000 || e.Length < 0 || e.Length > 2L << 30 ||
                            (e.ExternalAttributes & (int)FileAttributes.ReparsePoint) != 0 ||
                            ((e.ExternalAttributes >> 16) & 0xF000) == 0xA000)
                            throw new InvalidDataException("Invalid patch entry.");
                        string key = step.Cumulative ? PayloadPath(e.FullName) : UpdateEngine.Relative(e.FullName);
                        if (key != null) entries[key] = e;
                    }
                    var inventory = part.GetEntry((step.Cumulative ? "Files/" : "") + UpdateEngine.Inventory);
                    if (inventory == null || inventory.Length <= 0 || inventory.Length > Limit)
                        throw new InvalidDataException("Missing patch inventory.");
                    using (var input = inventory.Open())
                    using (var file = new Output(manifest, inventory.Length, delegate {})) input.CopyTo(file);
                    UpdateEngine.CompleteInventory(manifest, step.To);
                    if (step.Cumulative)
                    {
                        var target = UpdateEngine.Manifest(manifest);
                        if (keys.Select(PayloadPath).Any(k => k != null && !target.ContainsKey(k)) ||
                            target.Keys.Any(k => Template(k) && !keys.Contains("Defaults/" + k)))
                            throw new InvalidDataException("Update payload does not match its inventory.");
                    }
                    if (step != release.Route.Last()) File.Delete(manifest);
                }
                var files = UpdateEngine.Manifest(manifest);
                if (files.Count > 50000 || !Names.Equals(files[UpdateEngine.Inventory],release.ManifestHash))
                    throw new InvalidDataException("Incorrect target inventory.");
                int done = 0, last = -1;
                long total = 0;
                using (var zip = ZipFile.Open(output, ZipArchiveMode.Create))
                foreach (string key in files.Keys)
                {
                    int value = 70 + 29 * done++ / files.Count;
                    if (value != last) progress("Reusing installed files", last = value);
                    ZipArchiveEntry entry;
                    bool changed = entries.TryGetValue(key, out entry);
                    using (var input = changed ? entry.Open() : File.OpenRead(UpdateEngine.Local(Path.Combine(installed, key))))
                    using (var target = zip.CreateEntry(key, CompressionLevel.NoCompression).Open())
                    {
                        long length = changed ? entry.Length : input.Length;
                        if (length > 2L << 30 || (total += length) > 16L << 30)
                            throw new InvalidDataException("Update is too large.");
                        var buffer = new byte[81920];
                        int n;
                        while ((n = input.Read(buffer, 0, buffer.Length)) != 0)
                        {
                            if ((length -= n) < 0) throw new InvalidDataException("Invalid file length.");
                            target.Write(buffer, 0, n);
                        }
                        if (length != 0) throw new InvalidDataException("Incomplete update file.");
                    }
                }
                File.WriteAllText(output + ".sha256", UpdateEngine.Digest(output), Encoding.ASCII);
                progress("Ready to verify", 100);
            }
            finally { foreach (var part in parts) part.Dispose(); }
        }

        internal static void Prepare(Release release, string installed, string folder, Action<string,int> progress)
        {
            Prepare(release, installed, folder, progress, (id, output) =>
                Read(PathFor(id), release.Private, true, body => body.CopyTo(output, 131072)));
        }

        sealed class Output : FileStream
        {
            readonly long expected;
            readonly Action<long> report;
            public Output(string path, long size, Action<long> progress) :
                base(path, FileMode.CreateNew, FileAccess.Write, FileShare.None) { expected = size; report = progress; }
            public override void Write(byte[] data, int offset, int count)
            {
                if (Position + count > expected) throw new InvalidDataException("Download exceeded the expected size.");
                base.Write(data, offset, count);
                report(Position);
            }
        }

        static void Transfer(Release release, Asset[] files, string emptyFolder, Action<string,int> progress, Action<long,Stream> fetch)
        {
            if (Directory.EnumerateFileSystemEntries(emptyFolder).Any())
                throw new IOException("Expected an empty download folder.");
            long bytes = files.Sum(f => f.size), done = 0;
            if (new DriveInfo(Path.GetPathRoot(emptyFolder)).AvailableFreeSpace < bytes + 67108864)
                throw new IOException("Free more space on the download drive.");
            int last = -1;
            foreach (var asset in files)
            {
                string path = Path.Combine(emptyFolder, asset.name);
                using (var output = new Output(path, asset.size, n => {
                    int percent = (int)(99 * (done + n) / bytes);
                    if (percent == last) return;
                    last = percent;
                    progress("Downloading " + release.Tag + " from GitHub", percent);
                }))
                {
                    fetch(asset.id, output);
                    if (output.Length != asset.size) throw new InvalidDataException("Incomplete download. Check your connection.");
                }
                string hash;
                using (var sha = SHA256.Create())
                using (var file = File.OpenRead(path))
                    hash = BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").ToLowerInvariant();
                if (asset.digest != null && !Names.Equals(asset.digest, "sha256:" + hash))
                    throw new InvalidDataException("The download does not match GitHub's release digest.");
                if (asset.name == release.Zip)
                {
                    if (release.ManifestHash != null)
                    {
                        // Only the verified archive may supply the local installer inputs.
                        string manifest = Path.ChangeExtension(path, ".manifest.json");
                        using (var zip = ZipFile.OpenRead(path))
                        {
                            var entry = zip.GetEntry(UpdateEngine.Inventory);
                            if (entry == null || entry.Length <= 0 || entry.Length > Limit)
                                throw new InvalidDataException("Missing or invalid package inventory.");
                            using (var input = entry.Open())
                            using (var target = new Output(manifest, entry.Length, delegate {}))
                                input.CopyTo(target);
                        }
                        UpdateEngine.CompleteInventory(manifest, release.ManifestHash);
                        using (var stream = new FileStream(path + ".sha256", FileMode.CreateNew, FileAccess.Write))
                        using (var writer = new StreamWriter(stream, Encoding.ASCII)) writer.WriteLine(hash);
                    }
                    string checksum = File.ReadAllText(path + ".sha256").Trim();
                    if (!Names.Equals(checksum, hash) && !Names.Equals(checksum, hash + "  " + release.Zip))
                        throw new InvalidDataException("The downloaded ZIP does not match the release checksum.");
                }
                done += asset.size;
            }
            progress("Download verified", 100);
        }

        internal static void Download(Release release, string emptyFolder, Action<string,int> progress, Action<long,Stream> fetch)
        {
            Transfer(release, release.Files, emptyFolder, progress, fetch);
        }

        internal static bool Matches(Release release, string folder, string installed)
        {
            if (release.ManifestHash != null)
                return UpdateEngine.MatchesInventory(installed, release.ManifestHash);
            Asset manifest = release.Files[1];
            Transfer(release, new[] { manifest }, folder, delegate {}, (id, output) =>
                Read(PathFor(id), release.Private, true, body => body.CopyTo(output, 131072)));
            return UpdateEngine.MatchesRelease(installed, Path.Combine(folder, manifest.name));
        }

        public static void Download(Release release, string emptyFolder, Action<string,int> progress)
        {
            Download(release, emptyFolder, progress, (id, output) =>
                Read(PathFor(id), release.Private, true, body => body.CopyTo(output, 131072)));
        }
    }
}
