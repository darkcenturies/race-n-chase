"""Fixed presentation adapter checks. No game, assets or graphics device required."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/story"))
import fixedplay


class FixedPlayTests(unittest.TestCase):
    def test_only_outer_update_uses_fixed_time(self):
        timer = fixedplay.timer("""#ifdef FIX_BUGS
void CTimer::Update(void)
{
    static double frameTimeLogical = 0.0;
    ReadWallClock();
    // count frames as if we're running at 30 fps
    frameTimeLogical += dblUpdInMs;
}
#endif""")
        self.assertLess(timer.index("rncFixedUpdate = false;"), timer.index("ReadWallClock();"))
        self.assertLess(timer.index("ReadWallClock();"), timer.index("if (fixed)"))
        self.assertLess(timer.index("frameTime = dblUpdInMs * ms_fTimeScale;"),
                        timer.index("frameTimeLogical +="))

    def test_other_adapters_do_not_require_vc_inputs(self):
        for key in ("iii", "vc", "sa"):
            fixedplay.patch(key, Path("absent"))

    def test_incomplete_pose_contract_fails_closed(self):
        with self.assertRaisesRegex(ValueError, "entity contract"):
            fixedplay.movable("#pragma once\nstruct FixedTarget {};")

    def test_render_order_and_cutscene_gate(self):
        main = next((ROOT / "build/unified-openlcs").glob("reLCS-*/src/core/main.cpp"), None)
        if not main:
            self.skipTest("OpenLCS inputs not prepared")
        core = self.vc_core()
        result = fixedplay.main(main.read_text("latin1"), (core / "Fixed30.h").read_text("latin1"),
                                (core / "FixedPedPose.h").read_text("latin1"))
        check = result.split("static bool rncCanStep(void)")[1].split("\n}")[0]
        self.assertNotIn("CCutsceneMgr::", check)
        for gate in ("!CTimer::GetIsPaused()", "!CReplay::IsPlayingBack()"):
            self.assertIn(gate, check)
        idle = result.split("void\nIdle(void *arg)\n{")[1].split("\n}")[0]
        order = ["if (i) CShadows::ShadowsStoredToBeRendered = 0;", "runTick(true)",
                 "if (!rncCanStep())", "gameplay.capture(", "MovingPoses::visitAll(MovingPoses::Capture",
                 "FixedGameplay::RenderScope presentation", "CRenderer::ConstructRenderList();",
                 "MovingPoses::Scope worldPose", "CRenderer::PreRender();", "goto popret;"]
        positions = [idle.index(token) for token in order]
        self.assertEqual(positions, sorted(positions))
        self.assertNotIn("CTimer::Presentation()", result)
        self.assertEqual(idle.count("CGame::Process();"), 1)

    def vc_core(self):
        header = next((ROOT / "build/unified-vc").glob("reVC-*/src/core/FixedPedPose.h"), None)
        if not header:
            self.skipTest("VC inputs not prepared")
        return header.parent

    def test_pose_lifetime(self):
        # Exercise the actual imported pose history against one-slot synthetic
        # pools. Only the RenderWare maths and engine accessors are stand-ins.
        header = (self.vc_core() / "FixedPedPose.h").read_text("latin1")
        compiler = shutil.which("clang++") or shutil.which("g++")
        if os.environ.get("LLVM_ROOT"):
            compiler = shutil.which("clang++", path=str(Path(os.environ["LLVM_ROOT"]) / "bin")) or compiler
        if not compiler:
            self.skipTest("Set LLVM_ROOT for the C++ pose fixture")
        code = STUBS + fixedplay.movable(header) + PROBE
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / ("poses.exe" if os.name == "nt" else "poses")
            subprocess.run([compiler, "-std=c++17", "-x", "c++", "-", "-o", str(exe)],
                           input=code.encode(), cwd=work, check=True)
            env = os.environ.copy()
            env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
            subprocess.run([exe], cwd=work, env=env, check=True)


STUBS = r"""
#include <cassert>
#include <cmath>
#include <cstddef>
using int32 = int;
constexpr auto nil = nullptr;
enum { NUMVEHICLES = 1, NUMPEDS = 1, NUMOBJECTS = 1, rpCLUMP = 1, PED_EXIT_CAR = 3 };
int Min(int a, int b) { return a < b ? a : b; }
struct RwMatrix { float pos; };
struct RwFrame { RwMatrix matrix; };
RwMatrix *RwFrameGetMatrix(RwFrame *f) { return &f->matrix; }
void RwFrameUpdateObjects(RwFrame*) {}
namespace rw {
struct LocalPose { float rotation, translation; };
struct HAnimInterpFrame { float q, t; };
struct AnimInterpolator {
    int numNodes = 1, currentInterpKeyFrameSize = sizeof(HAnimInterpFrame);
    HAnimInterpFrame frame = {};
    void *getInterpFrame(int) { return &frame; }
};
bool isRigidTransform(RwMatrix) { return true; }
float length(float d) { return std::fabs(d); }
float sub(float a, float b) { return a-b; }
RwMatrix interpolateRigid(RwMatrix a, RwMatrix b, float t) { return {a.pos+(b.pos-a.pos)*t}; }
LocalPose interpolatePose(LocalPose a, LocalPose b, float t) {
    return {a.rotation+(b.rotation-a.rotation)*t, a.translation+(b.translation-a.translation)*t};
}
}
struct RpHAnimHierarchy { bool matrices = true; rw::AnimInterpolator *interpolator; int numNodes = 1; };
rw::AnimInterpolator anim;
RpHAnimHierarchy skin{true, &anim, 1};
int restored;
void RpHAnimHierarchyUpdateMatrices(RpHAnimHierarchy*) { ++restored; }
int RwObjectGetType(RwFrame*) { return rpCLUMP; }
RwFrame *rwObjectGetParent(RwFrame *f) { return f; }
RwFrame *RpClumpGetFrame(RwFrame *f) { return f; }
bool IsClumpSkinned(RwFrame*) { return true; }
RpHAnimHierarchy *GetAnimHierarchyFromSkinClump(RwFrame*) { return &skin; }
struct Entity { RwFrame *m_rwObject; int GetModelIndex() { return 1; } };
struct CVehicle : Entity { int m_vehType = 1; };
struct CObject : Entity { bool bIsPickup = false; bool GetIsStatic() { return false; } };
struct CPed : Entity {
    bool m_attachedTo = false, bVehExitWillBeInstant = false;
    CVehicle *m_pMyVehicle = nullptr;
    bool InVehicle() { return m_pMyVehicle; }
    bool EnteringCar() { return false; }
    int GetPedState() { return 0; }
    RwFrame *GetClump() { return m_rwObject; }
};
template<class T> struct Pool {
    T item{};
    int generation = 1;
    int GetSize() { return 1; }
    T *GetSlot(int) { return &item; }
    int GetJustIndex_NoFreeAssert(T*) { return 0; }
    int GetIndex(T*) { return generation; }
};
namespace CPools {
Pool<CVehicle> v; Pool<CObject> o; Pool<CPed> p;
auto GetVehiclePool() { return &v; }
auto GetObjectPool() { return &o; }
auto GetPedPool() { return &p; }
int GetVehicleRef(CVehicle*) { return v.generation; }
int GetObjectRef(CObject*) { return o.generation; }
int GetPedRef(CPed*) { return p.generation; }
}
namespace {
struct FixedGameplay {
    bool stale = false;
    bool active() const { return true; }
    bool stalled() const { return stale; }
    float renderAlpha() const { return 0.25f; }
};
"""

PROBE = r"""
int main() {
    using namespace MovingPoses;
    RwFrame vehicle{}, object{}, ped{};
    CPools::v.item.m_rwObject = &vehicle;
    CPools::p.item.m_rwObject = &ped;
    CPools::o.item.m_rwObject = &object;
    FixedGameplay game;
    visitAll(Capture, true, 0.f);
    vehicle.matrix.pos = object.matrix.pos = ped.matrix.pos = anim.frame.t = 4;
    visitAll(Capture, false, 0.f);
    { Scope scope(game); assert(vehicle.matrix.pos == 1 && object.matrix.pos == 1);
      assert(ped.matrix.pos == 1 && anim.frame.t == 1); }
    assert(vehicle.matrix.pos == 4 && object.matrix.pos == 4);
    assert(ped.matrix.pos == 4 && anim.frame.t == 4 && restored == 1);
    game.stale = true;
    { Scope scope(game); assert(vehicle.matrix.pos == 4); }
    game.stale = false;
    CPools::o.item.bIsPickup = true;
    CPools::p.item.m_attachedTo = true;
    { Scope scope(game); assert(vehicle.matrix.pos == 1 && object.matrix.pos == 4 && ped.matrix.pos == 4);
      ++CPools::v.generation; vehicle.matrix.pos = 7; }
    assert(vehicle.matrix.pos == 7);
    visitAll(Capture, false, 0.f);
    { Scope scope(game); assert(vehicle.matrix.pos == 7); }
    vehicle.matrix.pos = 8;
    visitAll(Capture, true, 0.f);
    { Scope scope(game); assert(vehicle.matrix.pos == 8); }
}
"""

if __name__ == "__main__":
    unittest.main()
