"""Exercise the generated Im3D upload and draw offsets without a graphics device."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.collection.d3d9_recovery import stream_immediate_3d


FIXTURE = r"""
#include <cassert>
using uint8 = unsigned char;
using uint16 = unsigned short;
using int32 = int;
struct Im3DVertex { float data[8]; };
constexpr int NUMINDICES=10000, NUMVERTICES=10000, D3DLOCK_NOOVERWRITE=1, D3DLOCK_DISCARD=2;
int im3dvertbuf, im3dindbuf, primType, primTypeMap[1], primCount=1;
enum D3DPRIMITIVETYPE { Dummy };
struct Lock { unsigned offset, size, mode; };
Lock vb, ib;
bool failV, failI;
uint8 *lockVertices(int,unsigned offset,unsigned size,unsigned mode) {
    vb={offset,size,mode}; static uint8 sink; return failV ? nullptr : &sink;
}
uint16 *lockIndices(int,unsigned offset,unsigned size,unsigned mode) {
    ib={offset,size,mode}; static uint16 sink; return failI ? nullptr : &sink;
}
void unlockVertices(int) {}
void unlockIndices(int) {}
int draws;
struct Device {
    void DrawPrimitive(int,int first,int) {
        assert(first*sizeof(Im3DVertex)==vb.offset); ++draws;
    }
    void DrawIndexedPrimitive(int,int first,int minimum,int count,int index,int) {
        assert(minimum==0 && count*sizeof(Im3DVertex)==vb.size && index*sizeof(uint16)==ib.offset);
        DrawPrimitive(0,first,1);
    }
} device, *d3ddevice=&device;
static int32 num3DVertices;
void openIm3D(void)
{
}
void transform(int numVertices) {
	uint8 *lockedvertices = lockVertices(im3dvertbuf, 0, numVertices*sizeof(Im3DVertex), D3DLOCK_DISCARD);
	if(!lockedvertices){ num3DVertices = 0; return; }
	unlockVertices(im3dvertbuf);
	num3DVertices = numVertices;
}
void draw(int numIndices) {
	if(!num3DVertices) return;
	uint16 *lockedindices = lockIndices(im3dindbuf, 0, numIndices*sizeof(uint16), D3DLOCK_DISCARD);
	if(!lockedindices) return;
	unlockIndices(im3dindbuf);
	d3ddevice->DrawPrimitive((D3DPRIMITIVETYPE)primTypeMap[primType], 0, primCount);
	d3ddevice->DrawIndexedPrimitive((D3DPRIMITIVETYPE)primTypeMap[primType], 0,
	                                0, num3DVertices,
	                                0, primCount);
}
void recreateDynamicVBs() {}
#include "d3ddevice.cpp"
int main() {
    openIm3D();
    int vertices=0, indices=0;
    for(int i=0; i<500; ++i) {
        transform(289);
        if(vertices+289>10000) vertices=0;
        assert(vb.offset==vertices*sizeof(Im3DVertex) && vb.mode==(vertices?1:2));
        vertices+=289;
        for(int repeat=0; repeat<2; ++repeat) {
            draw(1536);
            if(indices+1536>10000) indices=0;
            assert(ib.offset==indices*sizeof(uint16) && ib.mode==(indices?1:2));
            indices+=1536;
        }
    }
    assert(draws==2000);
    failV=true; transform(1); draw(1); failV=false;
    transform(10001); draw(1);
    transform(1); failI=true; draw(1); failI=false; draw(10001);
    assert(draws==2000);
    resetDevice(); draw(1); assert(draws==2000);
    transform(9999); draw(9999); assert(vb.mode==2 && ib.mode==2);
    transform(1); draw(1); assert(vb.mode==1 && ib.mode==1);
    transform(1); draw(1); assert(vb.mode==2 && ib.mode==2);
}
"""


class ImmediateStream(unittest.TestCase):
    def test_offsets_wrap_replay_and_reset(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            d3d = root / "vendor/librw/src/d3d"
            d3d.mkdir(parents=True)
            file = d3d / "d3dimmed.cpp"
            file.write_text(FIXTURE)
            (d3d/"d3ddevice.cpp").write_text("void resetDevice() {\n\trecreateDynamicVBs();\n}\n")

            def replace(text, old, new):
                self.assertEqual(text.count(old), 1)
                return text.replace(old, new)

            stream_immediate_3d(root, replace)
            source = file.read_text()
            self.assertIn("0, num3DVertices,\n\t                                firstIndex, primCount);", source)
            self.assertEqual(source.count("], first3DVertex,"), 2)
            if shutil.which("cl"):
                command = ["cl", "/nologo", "/EHsc", "/Feprobe.exe", str(file)]
            elif shutil.which("c++"):
                command = ["c++", "-std=c++14", str(file), "-o", "probe.exe"]
            else:
                self.skipTest("C++ compiler required for mock-device execution")
            subprocess.run(command, cwd=root, check=True)
            subprocess.run([root/"probe.exe"], cwd=root, check=True, timeout=10)
