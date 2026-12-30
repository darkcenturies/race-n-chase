"""Verify the updater's range reader. The public GitHub check is opt-in."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from tools.open_beta.build import scan_defender

ROOT = Path(__file__).resolve().parents[1]
CSC = Path(os.environ.get("SystemRoot", "C:/Windows")) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"

PROBE = r'''
using System;
using System.IO;
using System.Net;
using RaceNChase.Updater;

namespace RaceNChase.Updater {
    static class GitHubReleases {
        public const string Repo = "darkcenturies/race-n-chase";
    }
}

class Probe {
    sealed class Cancel : MemoryStream {
        public override void Write(byte[] data, int start, int count) {
            throw new OperationCanceledException();
        }
    }
    static void Reject<T>(Action action) where T:Exception {
        try { action(); } catch (T) { return; }
        throw new Exception("Expected " + typeof(T).Name);
    }
    static void Main(string[] args) {
        var client = new ReleaseRanges(1, 16);
        var output = new MemoryStream();
        switch(args[0]) {
        case "bounds":
            Reject<ArgumentOutOfRangeException>(() => new ReleaseRanges(0, 1));
            Reject<ArgumentOutOfRangeException>(() => new ReleaseRanges(1, -1));
            Reject<ArgumentOutOfRangeException>(() => client.Copy(-1, 1, output));
            Reject<ArgumentOutOfRangeException>(() => client.Copy(0, -1, output));
            Reject<ArgumentOutOfRangeException>(() => client.Copy(15, long.MaxValue, output));
            Reject<ArgumentOutOfRangeException>(() => client.Copy(16, 1, output));
            Reject<ArgumentOutOfRangeException>(() => client.Copy(17, 0, output));
            Reject<ArgumentNullException>(() => client.Copy(0, 1, null));
            Reject<ArgumentException>(() => client.Copy(0, 1, new MemoryStream(new byte[1], false)));
            client.Copy(16, 0, output);
            if (output.Length != 0) throw new Exception();
            break;
        case "redirect":
            const string url = "https://release-assets.githubusercontent.com/github-production-release-asset/" +
                "1506315958/5bc780aa-1762-40c3-85da-52672858a95c?example=1";
            if (ReleaseRanges.Redirect(url).AbsoluteUri != url) throw new Exception();
            foreach (var bad in new [] { null, "", "/", url.Replace("https:", "http:"),
                url.Replace("1506315958", "123"), url.Replace("//", "//user@"),
                url.Replace(".com/", ".com.example/"), url.Replace(".com/", ".com:8443/"),
                url.Replace("5bc780aa", "other/5bc780aa"), url + "#secret" })
                Reject<InvalidDataException>(() => ReleaseRanges.Redirect(bad));
            break;
        case "headers":
            var h = new WebHeaderCollection();
            foreach (var status in new [] {200,416})
                Reject<RangeUnavailableException>(() => client.Validate(status,h,16,10,6));
            foreach (var status in new [] {204,206,403,404,429,500})
                Reject<InvalidDataException>(() => client.Validate(status,h,6,10,6));
            foreach (var bad in new [] {"bytes 9-14/16","bytes 10-14/16","bytes 10-15/17",
                "bytes 10-15/*","bytes 10-15/16, bytes 0-2/16","bytes */16"}) {
                h["Content-Range"] = bad;
                Reject<InvalidDataException>(() => client.Validate(206,h,6,10,6));
            }
            h["Content-Range"] = "bytes 10-15/16";
            client.Validate(206,h,6,10,6);
            client.Validate(206,h,-1,10,6);
            Reject<InvalidDataException>(() => client.Validate(206,h,7,10,6));
            h["Content-Encoding"] = "gzip";
            Reject<InvalidDataException>(() => client.Validate(206,h,6,10,6));
            break;
        case "body":
            Reject<InvalidDataException>(() => ReleaseRanges.CopyExactly(new MemoryStream(new byte[2]),output,3));
            Reject<InvalidDataException>(() => ReleaseRanges.CopyExactly(new MemoryStream(new byte[4]),output,3));
            var input = new MemoryStream(new byte[130000]);
            Reject<OperationCanceledException>(() => ReleaseRanges.CopyExactly(input,new Cancel(),input.Length));
            if (input.Position > 65536) throw new Exception();
            break;
        case "github":
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
            const long length = 450287943;
            var live = new ReleaseRanges(968792429, length);
            live.Copy(length-22, 22, output);
            live.Copy(0, 4, output);
            Console.Write(BitConverter.ToString(output.ToArray()).Replace("-","").ToLowerInvariant());
            break;
        default: throw new Exception();
        }
    }
}
'''


@unittest.skipUnless(os.name == "nt" and CSC.is_file(), "Requires Windows .NET Framework")
class RangeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.folder = Path(temp.name)
        cls.exe = cls.folder / "probe.exe"
        (cls.folder / "Probe.cs").write_text(PROBE, encoding="utf-8")
        subprocess.run([CSC, "/nologo", "/target:exe", "/platform:x64", "/langversion:5",
                        "/warnaserror+", "/out:probe.exe", ROOT / "updater/ReleaseRanges.cs", "Probe.cs"],
                       check=True, cwd=cls.folder, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.folder)

    def probe(self, mode):
        return subprocess.check_output([self.exe, mode], text=True, cwd=self.folder,
                                       timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)

    def test_asset_and_request_bounds(self):
        self.probe("bounds")

    def test_only_same_repository_https_redirects(self):
        self.probe("redirect")

    def test_unsupported_and_corrupt_responses_are_distinct(self):
        self.probe("headers")

    def test_exact_bytes_and_cancellation(self):
        self.probe("body")

    @unittest.skipUnless(os.environ.get("RNC_LIVE_RELEASE_RANGES") == "1", "Public GitHub check")
    def test_public_r9_footer_and_header(self):
        self.assertEqual(self.probe("github"), "504b0506000000002407240781c80200b010d41a0000504b0304")
