"""Check the actual pixel shader exported by the Open Beta lighting mod."""
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


SOURCE = Path(__file__).resolve().parents[1] / "src/engine/integration"


def bytecode(header):
    data = header.read_text(encoding="ascii").split("const BYTE tileCode[] =", 1)[1]
    return bytes(map(int, re.findall(r"\d+", data)))


class LitTiles(unittest.TestCase):
    def test_world_shader_profile(self):
        # The three librw default vertex shaders use vs_2_0. D3D9 hardware
        # cannot link them with a shader model 3 pixel shader.
        shader = bytecode(SOURCE / "BetaTiles.inc")
        self.assertEqual(shader[:4], bytes.fromhex("0002ffff"))
        self.assertEqual(shader[-4:], bytes.fromhex("ffff0000"))
        for parameter in (b"surface", b"fogColor", b"lighting"):
            self.assertIn(parameter + b"\0", shader)

    @unittest.skipUnless(shutil.which("fxc"), "Windows SDK shader compiler")
    def test_generated_shader(self):
        with TemporaryDirectory() as work:
            output = Path(work) / "shader.inc"
            subprocess.run(["fxc", "/nologo", "/T", "ps_2_0", "/Vn", "tileCode",
                            "/Fh", output, "BetaTiles.hlsl"], cwd=SOURCE, check=True)
            self.assertEqual(bytecode(output), bytecode(SOURCE / "BetaTiles.inc"))
