"""Run the native coordinate adapter against an installed PC main script."""
import os
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[1]
PROBE = r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <io.h>
namespace CollectionFeatures {
bool story = false, city = true;
bool BetaStory() { return story; }
bool Component(const char*,bool) { return city; }
}
#include "BetaLocations.h"
struct Point {float x,y,z;};
int main(){
    using namespace CollectionFeatures;
    unsigned char code[108797], original[108797];
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    assert(fread(original,1,sizeof original,stdin)==sizeof original);
    memcpy(code,original,sizeof code);
    auto apply = [&](){ BetaLocations::Jumps(code,sizeof code); };
    auto same = [&](){ return !memcmp(code,original,sizeof code); };
    Point old[]={{174.0625f,-1259.5f,32.0625f},{145,-1584,30.6875f},{223.0625f,-272.1875f,16.0625f}};
    Point dest[]={{87,-1434,31.5f},{149.125f,-1534.3125f,30.6875f},{223,-268,17}};
    for(int i=0;i<3;i++){
        auto p=old[i];
        story=false; city=true; apply();
        assert(same() && !BetaLocations::Move(p));
        story=true;
        assert(BetaLocations::Move(p) && !memcmp(&p,&dest[i],sizeof p));
        assert(!BetaLocations::Move(p));
        city=false; apply();
        assert(same() && BetaLocations::Move(p) && !memcmp(&p,&old[i],sizeof p));
    }
    city=true;
    Point lift={-270.6875f,-631.5625f,72.25f};
    assert(!BetaLocations::Move(lift));
    BetaLocations::Jumps(code,450);
    assert(same());
    code[75534]^=1;apply();code[75534]^=1;
    assert(same());
    apply();apply();
    assert(!same());
    fwrite(code,1,sizeof code,stdout);
}
"""


class LocationTest(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt" and os.getenv("GTA_COLLECTION_ORIGINAL"),
                         "requires Windows and a local PC script")
    def test_story_map(self):
        data = (Path(os.environ["GTA_COLLECTION_ORIGINAL"]) / "data/main.scm").read_bytes()
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        with TemporaryDirectory() as work:
            (Path(work) / "probe.cpp").write_text(PROBE, encoding="utf-8")
            command = (f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 '
                       f'/I"{ROOT / "src/engine/integration"}" probe.cpp')
            subprocess.run(command, cwd=work, shell=True, check=True, creationflags=flags)
            actual = subprocess.check_output([Path(work) / "probe.exe"], input=data, cwd=work,
                                             timeout=15, creationflags=flags)
        expected = bytearray(data[:108797])
        for start, step, values in [
            (76436,3,[310,-856,3,4]), (76469,8,[323,-844,29]), (78583,3,[310,-832,6,3]),
            (76528,3,[11,-704,29.5,3,3,2]), (76567,8,[-1,-716,29]),
            (78453,3,[-15,-704,31,1,6,7])
        ]:
            for i, value in enumerate(values):
                offset = start+6+step*i
                self.assertEqual(expected[offset-1], 6)
                struct.pack_into("<h", expected, offset, int(value*16))
        self.assertEqual(actual, bytes(expected))
