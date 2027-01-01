"""Protect the content boundary in both regular sources and staged patches."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ModContent(unittest.TestCase):
    def test_external_tables_are_never_compiler_inputs(self):
        forbidden = ("mods/open_beta/locations.dat", "mods/open_beta/menu.tsv",
                     "mods/open_beta/team.txt", "OpenBetaPacks.inc")
        for path in (ROOT / "src").glob("*/sources.txt"):
            text = path.read_text(encoding="utf-8")
            for name in forbidden:
                self.assertNotIn(name, text, path)

    def test_migrated_content_does_not_return_to_the_player(self):
        # Distinctive content literals from the original compiled tables.
        markers = (b"1140.6875", b"1140.1875", b"1136.75", b"174.0625", b"1534.3125",
                   b"223.0625", b"ALEX MOREAU", b"REBELDAVID2010", b"Beta Claude Outfits",
                   b"Beta Cash Display Font", b"RNC_PACK_MEMBER(")
        for path in (ROOT / "src").rglob("*"):
            if path.suffix not in {".cpp", ".h", ".inc", ".patch", ".cs"} or not path.is_file():
                continue
            data = path.read_bytes()
            if path.suffix == ".patch":
                data = b"\n".join(line for line in data.splitlines() if line.startswith(b"+"))
            for marker in markers:
                if marker in data:
                    self.fail(f"{path} embeds {marker!r}. Keep the value with its mod.")
