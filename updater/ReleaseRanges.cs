using System;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Cache;

namespace RaceNChase.Updater
{
    // Only an unsupported range request permits a full-download fallback.
    internal sealed class RangeUnavailableException : IOException
    {
        internal RangeUnavailableException() : base("GitHub did not serve a partial download.") {}
    }

    internal sealed class ReleaseRanges
    {
        readonly long length;
        readonly Uri api;
        Uri endpoint;

        internal ReleaseRanges(long assetId, long length)
        {
            if (assetId <= 0) throw new ArgumentOutOfRangeException("assetId");
            if (length <= 0) throw new ArgumentOutOfRangeException("length");
            this.length = length;
            api = endpoint = new Uri("https://api.github.com/repos/" + GitHubReleases.Repo +
                "/releases/assets/" + assetId.ToString(CultureInfo.InvariantCulture));
        }

        internal static Uri Redirect(string location)
        {
            // GitHub uses the numeric repository ID in the signed download path.
            const string prefix = "https://release-assets.githubusercontent.com/github-production-release-asset/1506315958/";
            Uri next;
            Guid id;
            if (location == null || !location.StartsWith(prefix, StringComparison.Ordinal) ||
                !Uri.TryCreate(location, UriKind.Absolute, out next) || next.Fragment.Length != 0 ||
                !Guid.TryParseExact(next.Segments[next.Segments.Length-1], "D", out id) ||
                !location.StartsWith(prefix + id.ToString("D") + "?", StringComparison.Ordinal))
                throw new InvalidDataException("Unexpected GitHub release download location.");
            return next;
        }

        internal void Copy(long offset, long count, Stream destination)
        {
            if (offset < 0 || offset > length) throw new ArgumentOutOfRangeException("offset");
            if (count < 0 || count > length-offset) throw new ArgumentOutOfRangeException("count");
            if (destination == null) throw new ArgumentNullException("destination");
            if (!destination.CanWrite) throw new ArgumentException("Expected a writable stream.", "destination");
            if (count == 0) return;

            var url = endpoint;
            for (int redirects = 0; redirects <= 5; redirects++)
            {
                var request = (HttpWebRequest)WebRequest.Create(url);
                request.AllowAutoRedirect = false;
                request.UserAgent = "Race-n-Chase-Updater";
                request.Accept = "application/octet-stream";
                request.CachePolicy = new RequestCachePolicy(RequestCacheLevel.NoCacheNoStore);
                request.Timeout = 30000;
                request.ReadWriteTimeout = 60000;
                request.AddRange(offset, offset + count - 1);
                HttpWebResponse response;
                try { response = (HttpWebResponse)request.GetResponse(); }
                catch (WebException failure)
                {
                    using (var error = failure.Response as HttpWebResponse)
                    {
                        // A cached link can expire while the player reviews the update.
                        // Refresh only that link, once, before receiving any bytes.
                        if (redirects == 0 && url != api && error != null &&
                            (error.StatusCode == HttpStatusCode.Forbidden || error.StatusCode == HttpStatusCode.Unauthorized))
                        {
                            url = endpoint = api;
                            continue;
                        }
                        if (error != null && error.StatusCode == HttpStatusCode.RequestedRangeNotSatisfiable)
                            throw new RangeUnavailableException();
                        // Keep the temporary signed URL out of errors and logs.
                        throw new IOException("Unable to read the GitHub release asset (" + failure.Status + ").");
                    }
                }
                using (response)
                {
                    int status = (int)response.StatusCode;
                    if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)
                    {
                        url = Redirect(response.Headers[HttpResponseHeader.Location]);
                        continue;
                    }
                    Validate(status, response.Headers, response.ContentLength, offset, count);
                    using (var body = response.GetResponseStream()) CopyExactly(body, destination, count);
                    // Reuse the validated signed URL in memory for this asset only.
                    endpoint = url;
                    return;
                }
            }
            throw new IOException("Too many GitHub release redirects.");
        }

        internal void Validate(int status, WebHeaderCollection headers, long contentLength, long offset, long count)
        {
            if (status == 200 || status == 416) throw new RangeUnavailableException();
            string expected = String.Format(CultureInfo.InvariantCulture, "bytes {0}-{1}/{2}",
                offset, offset + count - 1, length);
            if (status != 206 || !String.Equals(headers[HttpResponseHeader.ContentRange], expected,
                StringComparison.OrdinalIgnoreCase) || (contentLength != -1 && contentLength != count) ||
                !String.IsNullOrEmpty(headers[HttpResponseHeader.ContentEncoding]))
                throw new InvalidDataException("Unexpected GitHub release byte range.");
        }

        internal static void CopyExactly(Stream body, Stream destination, long count)
        {
            byte[] buffer = new byte[Math.Min(count, 65536)];
            while (count > 0)
            {
                int n = body.Read(buffer, 0, (int)Math.Min(count, buffer.Length));
                if (n == 0) throw new InvalidDataException("Incomplete GitHub release byte range.");
                destination.Write(buffer, 0, n);
                count -= n;
            }
            if (body.ReadByte() != -1) throw new InvalidDataException("Oversized GitHub release byte range.");
        }
    }
}
