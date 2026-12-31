"""Use synthetic IMG members to test the loose files outside engine/recipes.gz."""
import base64
import os
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
import unittest
from xml.etree import ElementTree as ET

from mods.open_beta.original_payloads import annotate_models
from mods.open_beta.recipes import digest
from tools.open_beta.build import build_profile_library


MODEL = b"abcTest".ljust(2048, b"\0")
OTHER = b"other".ljust(2048, b"\0")


def directory(first):
    return (struct.pack("<II24s", first, 1, b"source.dff") +
            struct.pack("<II24s", 1 - first, 1, b"other.dff"))


def source(path):
    return {"models/gta3.img": MODEL + OTHER, "models/gta3.dir": directory(0)}[path]


def metadata():
    return (f'<original-files schema="2"><file scope="shared" folder="City" path="alias.dff">'
            f'<copy engine="re3" source="models/gta3.img" start="3" length="4" sha256="{digest(b"Test")}"/>'
            '</file><image><entry engine="re3" source="anim/cuts.img" start="0" length="2048"/>'
            '</image></original-files>').encode()


class OriginalModels(unittest.TestCase):
    def test_partial_member_and_alias_preserve_legacy_span(self):
        tagged = annotate_models(metadata(), source)
        result = ET.fromstring(tagged)
        part = result.find("file/copy")
        self.assertEqual(part.attrib.pop("member"), "source.dff")
        self.assertEqual(part.attrib.pop("offset"), "3")
        self.assertEqual(ET.tostring(result), ET.tostring(ET.fromstring(metadata())))
        self.assertEqual(annotate_models(tagged, source), tagged)

    def test_non_model_sources_and_invalid_ranges(self):
        other = metadata().replace(b"models/gta3.img", b"anim/cuts.img")
        self.assertEqual(annotate_models(other, lambda path: self.fail(path)), other)
        with self.assertRaisesRegex(ValueError, "Unexpected original model"):
            annotate_models(metadata().replace(b'start="3"', b'start="2"'), source)
        with self.assertRaisesRegex(ValueError, "outside GTA III member"):
            annotate_models(metadata().replace(b'start="3"', b'start="2047"'), source)

    @unittest.skipUnless(os.name == "nt", "Windows setup module")
    def test_reordered_models_preflight_and_restore(self):
        with TemporaryDirectory() as work:
            root = Path(work)
            models = root / "retail/models"
            models.mkdir(parents=True)
            (models / "gta3.img").write_bytes(OTHER + MODEL)
            (models / "gta3.dir").write_bytes(directory(1))
            tagged = annotate_models(metadata(), source)
            runtime = root / "cache/runtime"
            runtime.mkdir(parents=True)
            (runtime / "original-files.xml").write_bytes(tagged)
            layout = ET.Element("layout")
            row = ET.SubElement(layout, "metadata", path="runtime/original-files.xml", sha=digest(tagged))
            row.text = base64.b64encode(tagged).decode("ascii")
            ET.ElementTree(layout).write(root / "layout.xml")
            build_profile_library(root, integrated=True, standalone=True)
            compiler = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"
            (root / "Probe.cs").write_text(PROBE, encoding="ascii")
            subprocess.run([compiler, "/nologo", "/warnaserror+", "/platform:x64",
                            "/addmodule:Collection.netmodule", "Probe.cs"], cwd=root, check=True)
            result = subprocess.run([root / "Probe.exe"], cwd=root, capture_output=True,
                                    timeout=30, creationflags=subprocess.CREATE_NO_WINDOW)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


PROBE = r"""
using System;
using System.IO;
using System.Linq;
using System.Xml.Linq;
using GtaCollection;

class Probe {
    static void Reject(Action action) {
        try { action(); } catch (InvalidDataException) { return; }
        throw new Exception("Invalid model accepted");
    }

    static int Main() {
        try {
            string root = Path.GetFullPath("cache"), original = Path.GetFullPath("retail");
            string folder = Directory.CreateDirectory("cache/City").FullName;
            string output = Path.Combine(folder, "alias.dff");
            var file = OriginalPayloads.Read(root)["shared/City"].Single();
            var layout = XElement.Load("layout.xml");
            var index = new BetaAssets.ModelIndex(original);
            using (var img = File.OpenRead("retail/models/gta3.img")) {
                img.Position = 17;
                OriginalPayloads.VerifyModels(layout, index, img);
                if (img.Position != 17) return 1;
                var invalid = new XElement(layout);
                invalid.Element("metadata").SetAttributeValue("sha", "bad");
                Reject(() => OriginalPayloads.VerifyModels(invalid, index, img));
            }
            Func<bool> restore = () => OriginalPayloads.Restore(root, folder, file, engine => original);
            if (!restore() || File.ReadAllText(output) != "Test" || restore()) return 2;
            File.Delete(output);
            var copy = file.Element("copy");
            copy.Attribute("member").Remove();
            Reject(() => restore());
            copy.Attribute("offset").Remove();
            copy.SetAttributeValue("start", 2051);
            if (!restore() || File.ReadAllText(output) != "Test") return 3;
            File.Delete(output);
            using (var img = File.OpenWrite("retail/models/gta3.img")) {
                img.Position = 2051;
                img.WriteByte(0);
            }
            using (var img = File.OpenRead("retail/models/gta3.img")) {
                img.Position = 17;
                Reject(() => OriginalPayloads.VerifyModels(layout, index, img));
                if (img.Position != 17) return 4;
            }
            Reject(() => restore());
            if (Directory.GetFiles(folder).Length != 0) return 5;
            return 0;
        } catch (Exception ex) { Console.Error.WriteLine(ex); return 6; }
    }
}
"""
