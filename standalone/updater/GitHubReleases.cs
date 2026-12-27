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
        internal bool Private;
        internal string ManifestHash;
        internal GitHubReleases.Asset[] Files;
        internal Release() {}
    }

    public static class GitHubReleases
    {
        public const string Repo = "darkcenturies/race-n-chase";
        const string Route = "/repos/" + Repo + "/releases";
        const string Api = "https://api.github.com";
        const string Prefix = "Race-n-Chase-Open-Beta-Win64";
        const int Limit = 16 * 1024 * 1024;
        const string Login = "This release feed needs access. Sign in with GitHub CLI (gh auth login) using an account that can read " + Repo + ".";
        static readonly StringComparer Names = StringComparer.OrdinalIgnoreCase;
        static readonly Regex Bundle = new Regex(@"\A" + Prefix + @"(?:-[a-zA-Z0-9][a-zA-Z0-9._-]{0,60})?\.zip\z", RegexOptions.IgnoreCase);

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

        static Release Choose(IEnumerable<Item> items, bool previews)
        {
            var item = items.Where(i => i.draft == false && i.prerelease.HasValue && (previews || !i.prerelease.Value)
                && i.published_at != null && i.assets != null && i.assets.Any(a => a.name != null &&
                    a.name.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase) &&
                    (a.name.EndsWith(".zip", StringComparison.OrdinalIgnoreCase) || a.name.EndsWith(".zip.sha256", StringComparison.OrdinalIgnoreCase)
                     || a.name.EndsWith(".manifest.json", StringComparison.OrdinalIgnoreCase))))
                .OrderByDescending(i => DateTimeOffset.Parse(i.published_at, CultureInfo.InvariantCulture)).FirstOrDefault();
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
            return new Release { Tag = item.tag_name, Preview = item.prerelease.Value, Files = files.ToArray(), ManifestHash = manifestHash,
                Published = DateTimeOffset.Parse(item.published_at, CultureInfo.InvariantCulture),
                Page = "https://github.com/" + Repo + "/releases/tag/" + Uri.EscapeDataString(item.tag_name) };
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
