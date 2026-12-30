"""Exercise Classic's material replay constants without a graphics device."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


PROBE = r"""
#include <cassert>
#include <cstring>
#define SUCCEEDED(hr) ((hr)>=0)
struct IDirect3DDevice9 {
    unsigned calls=0;
    bool fail=false;
    int SetVertexShaderConstantF(unsigned first,const float*,unsigned count) {
        assert(first==240 && count==2);
        ++calls;
        return fail ? -1 : 0;
    }
};
MATERIAL_CONSTANTS
int main() {
    IDirect3DDevice9 device;
    float data[2][4]{};
    MaterialConstants first;
    first.Upload(&device,data,true);
    first.Upload(&device,data,true);
    assert(device.calls==1);
    for(unsigned i=0;i<8;++i) {
        data[i/4][i%4]=float(i+1);
        first.Upload(&device,data,true);
        first.Upload(&device,data,true);
        assert(device.calls==i+2);
    }
    // A failed write must invalidate even the last successful value.
    device.fail=true;
    data[0][0]=42;
    first.Upload(&device,data,true);
    device.fail=false;
    data[0][0]=1;
    first.Upload(&device,data,true);
    assert(device.calls==11);
    MaterialConstants next;
    next.Upload(&device,data,true);
    assert(device.calls==12);
    next.Upload(&device,data,false);
    next.Upload(&device,data,false);
    assert(device.calls==14);
}
"""


class PixelConstants(unittest.TestCase):
    def test_material_uploads(self):
        source = (Path(__file__).resolve().parents[1] / "src/renderer/PixelHost.cpp").read_text()
        helper = source[source.index("struct MaterialConstants {"):source.index("struct MaterialCapture {")]
        atomic = source[source.index("void Atomic(rw::Atomic* atomic)"):source.index("void Entity(CEntity* entity)")]
        self.assertLess(atomic.index("uploadSkinMatrices"), atomic.index("MaterialConstants constants;"))
        self.assertLess(atomic.index("MaterialConstants constants;"), atomic.index("for(unsigned i="))
        self.assertIn("Re3View.classic && header->numMeshes>1", atomic)
        self.assertIn("constants.Upload(device,data,reuse);", atomic)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            file = root / "probe.cpp"
            file.write_text(PROBE.replace("MATERIAL_CONSTANTS", helper))
            if shutil.which("cl"):
                command = ["cl", "/nologo", "/EHsc", "/Feprobe.exe", str(file)]
            elif shutil.which("c++"):
                command = ["c++", "-std=c++14", str(file), "-o", "probe.exe"]
            else:
                self.skipTest("C++ compiler required for mock-device execution")
            subprocess.run(command, cwd=root, check=True)
            subprocess.run([root / "probe.exe"], cwd=root, check=True, timeout=10)
