"""Exercise the generated Im3D upload and draw offsets without a graphics device."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests.engine import staged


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
// No device memory in the mock. The offset checks run on the production lock and draw calls.
#define memcpy(dst, src, size) ((void)0)
STREAM_INIT
}
void transform(int numVertices) {
    VERTEX_UPLOAD
    num3DVertices = numVertices;
}
void draw(int numIndices) {
    INDEX_UPLOAD
    DRAW_CALLS
}
void recreateDynamicVBs() {}
void resetDevice() {
    RESET_STREAM
}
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
            files = staged()
            source = files["engine/vendor/librw/src/d3d/d3dimmed.cpp"]
            device = files["engine/vendor/librw/src/d3d/d3ddevice.cpp"]

            def block(text, start, end):
                begin = text.index(start)
                return text[begin:text.index(end, begin)]

            # Leave out shader setup, device state and optional draw replays.
            source = source[source.index("static int32 num3DVertices;"):]
            init = block(source, "static int32 num3DVertices;", "D3DVERTEXELEMENT9 elements")
            vertices = block(source, "if(numVertices <= 0", "setStreamSource(")
            indices = block(source[source.index("im3DRenderIndexedPrimitive("):],
                            "if(num3DVertices == 0) return;", "setIndices(")
            draws = []
            for method in ("DrawPrimitive", "DrawIndexedPrimitive"):
                call = "d3ddevice->" + method + "("
                draws.append(block(source, call, ";") + ";")
            self.assertIn("0, num3DVertices,\n\t                                firstIndex, primCount);", draws[1])
            self.assertTrue(all("], first3DVertex," in call for call in draws))
            reset = block(device, "recreateDynamicVBs();", "resetIm3DStream();") + "resetIm3DStream();"
            file = root / "probe.cpp"
            file.write_text(FIXTURE.replace("STREAM_INIT", init).replace("VERTEX_UPLOAD", vertices)
                            .replace("INDEX_UPLOAD", indices).replace("DRAW_CALLS", "\n".join(draws))
                            .replace("RESET_STREAM", reset))
            if shutil.which("cl"):
                command = ["cl", "/nologo", "/EHsc", "/Feprobe.exe", str(file)]
            elif shutil.which("c++"):
                command = ["c++", "-std=c++14", str(file), "-o", "probe.exe"]
            else:
                self.skipTest("C++ compiler required for mock-device execution")
            subprocess.run(command, cwd=root, check=True)
            subprocess.run([root/"probe.exe"], cwd=root, check=True, timeout=10)
