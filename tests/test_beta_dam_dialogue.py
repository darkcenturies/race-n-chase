"""Check the Story voice reader with synthetic PCM, without a game or audio device."""
import os
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
import unittest


ROOT = Path(__file__).resolve().parents[1]
LIMITS = tuple(ms * 44100 // 1000 for ms in (2170, 2500, 2500, 2680, 3030))

PROBE = r"""
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
using uint32 = unsigned;
using int16 = short;
const char* Re3UserFilesFolder() { return "story"; }
#include "reader.inc"
}
int main(int argc, char**) {
    using namespace BetaDamDialogue;
    std::vector<int16> lines[LineCount];
    for (auto& line : lines) line.push_back(-1);
    const bool expect = argc == 2;
    if (LoadLocal(lines) != expect) return 1;
    for (int i=0; i<LineCount; ++i) {
        if (!expect) {
            if (lines[i].size()!=1 || lines[i][0]!=-1) return 2;
        } else {
            if (lines[i].size()!=Frames(script[i].maxMs)) return 3;
            if (lines[i].front()!=i+1234 || lines[i].back()!=-i-2345) return 4;
        }
    }
}
"""


def pack(lengths=LIMITS, rate=44100, count=5):
    header = struct.pack("<8sII5I", b"RNCVOX1\0", rate, count, *lengths)
    return header + b"".join(struct.pack("<h", 1234 + i) + bytes(2 * (n - 2)) +
                             struct.pack("<h", -2345 - i) for i, n in enumerate(lengths) if n)


@unittest.skipUnless(os.name == "nt", "Windows Story player")
class DamDialogue(unittest.TestCase):
    def test_only_complete_takes_replace_the_script(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        source = (ROOT / "src/engine/integration/BetaDamDialogue.inc").read_text(encoding="utf-8")
        reader = source[source.index("namespace BetaDamDialogue {"):source.index("struct Track {")]
        with TemporaryDirectory() as temp:
            work = Path(temp)
            (work / "reader.inc").write_text(reader, encoding="utf-8")
            (work / "probe.cpp").write_text(PROBE, encoding="utf-8")
            command = f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 probe.cpp'
            subprocess.run(command, cwd=work, shell=True, check=True, creationflags=flags)
            target = work / "story/dam-dialogue.dat"
            target.parent.mkdir()

            def check(label, payload=None, valid=False):
                with self.subTest(case=label):
                    if payload is not None:
                        target.write_bytes(payload)
                    args = [work / "probe.exe"] + (["valid"] if valid else [])
                    subprocess.run(args, cwd=work, check=True, timeout=15, creationflags=flags)

            data = pack()
            check("missing")
            check("all five at the duration limits", data, True)
            check("unknown version", b"RNCVOX2" + data[7:])
            check("wrong sample rate", pack(rate=48000))
            check("wrong line count", pack(count=4))
            check("short header", data[:35])
            check("partial final line", data[:-1])
            check("extra bytes", data + b"\0")
            check("empty line", pack((*LIMITS[:2], 0, *LIMITS[3:])))
            for i, n in enumerate(LIMITS):
                check(f"line {i} too long", pack((*LIMITS[:i], n + 1, *LIMITS[i+1:])))
