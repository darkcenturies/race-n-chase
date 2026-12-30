"""Exercise the actual pool flags and per-camera shadow traversal."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests.engine import staged


PROBE = r"""
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
using int32 = int;
using uint32 = unsigned;
using uint8 = unsigned char;
#define nil nullptr
#define FIX_BUGS
#define debug(...) ((void)0)
POOL
struct CEntity { int position; };
struct Large : CEntity { int padding[15]; };
struct ShadowCandidate { int position; };
struct { bool classic; } Re3View;
namespace rw { struct Camera { int range; }; }
std::vector<ShadowCandidate> shadowCandidates;
int visits;
bool GetCandidate(CEntity* entity, ShadowCandidate& candidate) {
    ++visits;
    candidate.position = entity->position;
    return true;
}
unsigned DrawCandidate(const ShadowCandidate& c, rw::Camera* camera) {
    return c.position < camera->range;
}
using Pool = CPool<CEntity,Large>;
Pool world(73), empty(3);
namespace CPools {
    Pool* GetBuildingPool() { return &world; }
    Pool* GetTreadablePool() { return &empty; }
    Pool* GetObjectPool() { return &empty; }
    Pool* GetVehiclePool() { return &empty; }
    Pool* GetPedPool() { return &empty; }
}
TRAVERSAL
unsigned capture(bool firstCamera, int range) {
    if (firstCamera) shadowCandidates.clear();
    rw::Camera view{range};
    auto* camera = &view;
    unsigned count = 0;
    auto* casters = &count;
    CAMERAS
    return count;
}
void verify(Pool& pool) {
    std::vector<CEntity*> actual, expected;
    for (int i=0;i<pool.GetSize();++i)
        if (auto* e=pool.GetSlot(i)) expected.push_back(e);
    VisitPixelPool(&pool,[&](CEntity* e){actual.push_back(e);});
    assert(actual==expected);
}
int main() {
    for(bool classic : {false,true}) {
        Re3View.classic=classic;
        for(int size=1;size<=73;++size) {
            Pool p(size);
            for (int i=0;i<size;++i) p.SetId(i,(i*17)&127);
            verify(p);
            for(int i=0;i<size;i+=3) p.New((i<<8)|5)->position=i;
            verify(p);
            uint8* flags; Large* entries;
            p.Store(flags,entries);
            for(int i=0;i<size;++i) p.SetIsFree(i,false);
            verify(p);
            p.CopyBack(flags,entries);
            verify(p);
        }
        visits=0;
        world.New(0)->position=1;
        world.New((72<<8)|3)->position=20;
        assert(capture(true,10)==1);
        assert(capture(false,30)==2); // Outside the first camera, inside the second.
        assert(visits==(classic?2:4));
        world.Delete(world.GetSlot(72));
        world.GetSlot(0)->position=25;
        assert(capture(true,10)==0);
        assert(capture(false,30)==1);
        world.Delete(world.GetSlot(0));
    }
}
"""


class PixelTraversalTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("cl"), "Requires Visual C++")
    def test_pool_order_replay_and_camera_groups(self):
        templates = staged()["core/templates.h"]
        start = templates.index("#define POOLFLAG_ID")
        pool = templates[start:templates.index("\n};", start)+3]
        src = (Path(__file__).resolve().parents[1] / "src/renderer/PixelHost.cpp").read_text()
        start = src.index("template<class Pool,class Visitor> void VisitPixelPool")
        traversal = src[start:src.index("uint32_t CaptureCamera(", start)]
        cameras = src.split("shadowPass=true;", 1)[1].split("shadowPass=false;", 1)[0]
        self.assertIn("void EndCapture(void*){\n    shadowCandidates.clear();", src)
        code = PROBE.replace("\nPOOL\n", "\n"+pool+"\n").replace("TRAVERSAL", traversal).replace("CAMERAS", cameras)
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            (folder/"test.cpp").write_text(code)
            subprocess.run(["cl", "/nologo", "/EHsc", "/std:c++17", "test.cpp"], cwd=folder, check=True)
            subprocess.run([folder/"test.exe"], cwd=folder, check=True, timeout=15)

