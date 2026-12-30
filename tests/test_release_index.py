"""Read local synthetic release ranges with the production .NET Framework index."""
import io
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import zipfile

from tools.open_beta.build import scan_defender

if __package__:
    from .test_update_engine import CSC, ROOT
else:
    from test_update_engine import CSC, ROOT


CLI = r'''
using System;
using System.IO;
using RaceNChase.Updater;

class IndexProbe {
    static int Main(string[] args) {
        try {
            using (var file = File.OpenRead(args[0])) {
                int request = 0;
                var zip = new ReleaseIndex(file.Length, (offset, size, target) => {
                    Console.WriteLine(offset + " " + size);
                    file.Position = offset;
                    request++;
                    if (args[2] == "short" + request) size--;
                    byte[] buffer = new byte[32768];
                    while (size > 0) {
                        int n = file.Read(buffer, 0, (int)Math.Min(buffer.Length, size));
                        if (n == 0) throw new Exception("Read past ZIP end.");
                        target.Write(buffer, 0, n);
                        size -= n;
                    }
                    if (args[2] == "long" + request) target.WriteByte(0);
                });
                if (args[1] == "all") {
                    foreach (var member in zip.Files.Values)
                        zip.Extract(member, Stream.Null);
                    return 0;
                }
                var item = zip.Files[args[1]];
                Console.WriteLine(item.Start + " " + item.End + " " + item.Length);
                using (var output = File.Create(args[3])) zip.Extract(item, output);
            }
            return 0;
        } catch (InvalidDataException e) {
            Console.Error.WriteLine(e);
            return 2;
        }
    }
}
'''


def archive(*items):
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", zipfile.ZIP_DEFLATED) as writer:
        for name, payload in items:
            writer.writestr(name, payload)
    return bytearray(data.getvalue())


@unittest.skipUnless(os.name == "nt" and CSC.is_file(), "Requires Windows .NET Framework")
class ReleaseIndexTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.folder = Path(temp.name)
        cls.app = cls.folder / "IndexProbe.exe"
        (cls.folder / "IndexProbe.cs").write_text(CLI, encoding="utf-8")
        src = ROOT / "updater"
        subprocess.run([CSC, "/nologo", "/target:exe", "/platform:x64", "/warnaserror+",
                        "/r:System.IO.Compression.dll", "/r:System.IO.Compression.FileSystem.dll",
                        "/r:System.Web.Extensions.dll", "/r:System.Xml.Linq.dll",
                        "/out:" + cls.app.name, src / "UpdateEngine.cs", src / "ReleaseIndex.cs", "IndexProbe.cs"],
                       check=True, cwd=cls.folder, creationflags=subprocess.CREATE_NO_WINDOW)
        scan_defender(cls.folder)

    def setUp(self):
        tree = tempfile.TemporaryDirectory(dir=self.folder)
        self.addCleanup(tree.cleanup)
        self.root = Path(tree.name)
        self.output = self.root / "output"
        self.package = self.root / "release.zip"

    def probe(self, data, name="item", mode="", error=False):
        self.package.write_bytes(data)
        result = subprocess.run([self.app, self.package, name, mode, self.output], cwd=self.root, capture_output=True,
                                text=True, timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
        self.assertEqual(result.returncode, 2 if error else 0, result.stdout + result.stderr)
        return [tuple(map(int, row.split())) for row in result.stdout.splitlines()]

    def test_exact_selected_ranges(self):
        for method in (zipfile.ZIP_DEFLATED, zipfile.ZIP_STORED):
            for payload in (b"", b"repeated" * 64000):
                with self.subTest(method=method, size=len(payload)):
                    item = zipfile.ZipInfo("folder/tést.dff")
                    item.compress_type = method
                    data = archive(("before", b"x" * 1000), (item, payload), ("after", b"y" * 9000))
                    with zipfile.ZipFile(io.BytesIO(data)) as z:
                        start = z.infolist()[1].header_offset
                        end = z.infolist()[2].header_offset
                        expected = [(len(data)-22, 22), (z.start_dir, len(data)-22-z.start_dir),
                                    (start, end, len(payload)), (start, end-start)]
                    self.assertEqual(self.probe(data, "FOLDER/tést.dff"), expected)
                    self.assertEqual(self.output.read_bytes(), payload)

    def test_large_stored_member(self):
        item = zipfile.ZipInfo("item")
        payload = b"storage" * 700000
        self.probe(archive((item, payload)))
        self.assertEqual(self.output.read_bytes(), payload)

    def test_exact_delivery_in_each_callback(self):
        data = archive(("item", b"sample"))
        for mode in ("short", "long"):
            for request in (1, 2, 3):
                with self.subTest(mode=mode, request=request):
                    self.probe(data, mode=mode + str(request), error=True)

    def test_invalid_paths_and_conflicts(self):
        for name in ("../item", "x:N", "NUL.txt", "ending.", "ITEM", "item/child", "dir/"):
            with self.subTest(name=name):
                self.assertEqual(len(self.probe(archive(("item", b""), (name, b"")), error=True)), 2)
        # ZipInfo normalizes backslashes on Windows. Inject the actual bytes.
        for byte in (0xff, ord("\\")):
            data = archive(("item", b"ok"))
            data[data.index(b"PK\x01\x02") + 47] = byte
            self.assertEqual(len(self.probe(data, error=True)), 2)

    def test_end_record_and_directory_are_bounded(self):
        raw = archive(("item", b"first"), ("second", b"last"))
        self.assertEqual(self.probe(raw[:21], error=True), [])
        for offset in (-22, -18, -14, -10, -6, -2):
            with self.subTest(offset=offset):
                data = raw.copy()
                data[offset] ^= 1
                self.assertEqual(len(self.probe(data, error=True)), 1)
        directory = raw.index(b"PK\x01\x02")
        second = raw.index(b"PK\x01\x02", directory + 1)
        for offset, fmt, value in ((directory, "I", 0), (directory+8, "H", 1), (directory+8, "H", 8),
                                   (directory+10, "H", 12), (directory+24, "I", 2**31+1),
                                   (directory+28, "H", 900), (directory+30, "H", 1), (directory+32, "H", 4),
                                   (directory+34, "H", 2), (directory+38, "I", 0xa0000000),
                                   (directory+38, "I", 0x400), (directory+42, "I", 1),
                                   (second+42, "I", 0), (second+42, "I", 100), (second+20, "I", 2)):
            with self.subTest(offset=offset, value=value):
                data = raw.copy()
                struct.pack_into("<"+fmt, data, offset, value)
                self.assertEqual(len(self.probe(data, error=True)), 2)

    def test_local_header_must_match_before_output(self):
        raw = archive(("item", b"sample"))
        for offset in (0, 4, 6, 8, 10, 14, 18, 22, 26, 28, 30):
            with self.subTest(offset=offset):
                data = raw.copy()
                data[offset] ^= 1
                self.probe(data, error=True)
                self.assertEqual(self.output.read_bytes(), b"")

    def test_bad_output_size_truncation_and_trailing_data(self):
        payload = b"sample" * 50000
        raw = archive(("item", payload))
        directory = raw.index(b"PK\x01\x02")
        for size in (1, len(payload)-1, len(payload)+1):
            with self.subTest(size=size):
                data = raw.copy()
                for pos in (22, directory+24):
                    struct.pack_into("<I", data, pos, size)
                self.probe(data, error=True)
                self.assertLessEqual(self.output.stat().st_size, size)
        # Keep the whole directory consistent with the new compressed length.
        # One missing terminator byte can still produce all the original text.
        for change in (-1, 1):
            with self.subTest(change=change):
                data = raw[:directory+min(0, change)] + b"\0" * max(0, change) + raw[directory:]
                for pos in (18, directory+change+20, -6):
                    old, = struct.unpack_from("<I", data, pos)
                    struct.pack_into("<I", data, pos, old + change)
                self.probe(data, error=True)
