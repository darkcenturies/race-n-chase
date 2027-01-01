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
// Bounds from the PC ModelIndices and WeaponType enums for this isolated reader.
enum { MI_COP=1, MI_ARMY=4, MI_SPECIAL01=26, MI_SPECIAL04=29 };
enum eWeaponType { WEAPONTYPE_COLT45=2, WEAPONTYPE_SNIPERRIFLE=7 };
const char* Re3UserFilesFolder() { return "story"; }
#include "ModData.h"
#include "reader.inc"
}
#include "direction.inc"
int main(int argc, char**) {
    if (argc==3) return Plan().valid && Motion().valid ? 10 : 0;
    if (argc==4) return !Plan().valid || Plan().x!=100.f || !Motion().valid || Motion().aimKick!=.2f ? 11 : 0;
    if (!Motion().valid || !Plan().valid || Plan().shots[0].size()!=5 || Plan().shots[2].size()!=3) return 9;
    using namespace BetaDamDialogue;
    std::vector<int16> lines[LineCount];
    for (auto& line : lines) line.push_back(-1);
    const bool expect = argc == 2;
    if (LoadLocal(lines) != expect) return 1;
    for (int i=0; i<LineCount; ++i) {
        if (!expect) {
            if (lines[i].size()!=1 || lines[i][0]!=-1) return 2;
        } else {
            if (lines[i].size()!=Frames(Script()[i].maxMs)) return 3;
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
            headers = ROOT / "src/engine/integration"
            scene = (headers / "BetaDamScene.inc").read_text(encoding="utf-8")
            direction = scene[scene.index("struct Shot {"):scene.index("static bool Enabled()")]
            motion = (headers / "BetaDamMotion.inc").read_text(encoding="utf-8")
            direction += motion[motion.index("struct PerformanceData {"):motion.index("enum Bone")]
            (work / "direction.inc").write_text(direction, encoding="utf-8")
            (work / "reader.inc").write_text(reader, encoding="utf-8")
            (work / "probe.cpp").write_text(PROBE, encoding="utf-8")
            command = f'call "{setup}" && cl /nologo /EHsc /std:c++17 /I"{headers}" probe.cpp'
            result = subprocess.run(command, cwd=work, shell=True, capture_output=True, creationflags=flags)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            table = ROOT / "mods/open_beta/data/missions.tsv"
            env = dict(os.environ, GTA_COLLECTION_TABLE_missions=str(table))
            alternative = work / "other.tsv"
            override = dict(os.environ, GTA_COLLECTION_TABLE_missions=str(alternative))
            original = table.read_text(encoding="utf-8")
            for case in (None, original.replace("shot\t1\t", "shot\t2\t"), original.replace("3.25", "nan"),
                         original.replace("C1_TEX", "../outside"),
                         original.replace("pose\tlead", "pose\twitness"),
                         original.replace("\t.08\t.38\t", "\t.5\t.38\t"),
                         original.replace("\t30.\t23.", "\t0\t23."),
                         original.replace("\t.49\t.85", "\t.49\t1.1"),
                         original.replace("\t.49\t.85", "\t.49\tnan")):
                if case is not None:
                    alternative.write_text(case, encoding="utf-8")
                subprocess.run([work / "probe.exe", "invalid", "scene"], cwd=work, check=True,
                               env=override, creationflags=flags)
            changed = original.replace("-1170.4", "100").replace("\t.001\t.17\t", "\t.001\t.2\t")
            alternative.write_text(changed, encoding="utf-8")
            subprocess.run([work / "probe.exe", "changed", "scene", "location"], cwd=work,
                           check=True, env=override, creationflags=flags)
            target = work / "story/dam-dialogue.dat"
            target.parent.mkdir()

            def check(label, payload=None, valid=False):
                with self.subTest(case=label):
                    if payload is not None:
                        target.write_bytes(payload)
                    args = [work / "probe.exe"] + (["valid"] if valid else [])
                    subprocess.run(args, cwd=work, check=True, timeout=15, env=env, creationflags=flags)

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
