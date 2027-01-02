"""Exercise the actual adapted wheel history with one synthetic vehicle slot."""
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
import motion


class MotionPoseTests(unittest.TestCase):
    def test_suspension_turns_and_restore(self):
        vc = ROOT / "build/unified-vc"
        main = next((ROOT / "build/unified-openlcs").glob("reLCS-*/src/core/main.cpp"), None)
        pose = next(vc.glob("reVC-*/src/core/FixedPedPose.h"), None)
        math = next(vc.glob("librw-vulkan-*/src/rwfixedstep.h"), None)
        if not (pose and main and math):
            self.skipTest("Prepare the two fixed-step sources")
        path = str(Path(os.environ.get("LLVM_ROOT", "")) / "bin")
        compiler = shutil.which("clang++", path=path) or shutil.which("clang++") or shutil.which("g++")
        if not compiler:
            self.skipTest("Set LLVM_ROOT for the wheel test")

        code = fixedplay.main(main.read_text("latin1"), pose.with_name("Fixed30.h").read_text("latin1"),
                              pose.read_text("latin1"))
        code = motion._stories(code)
        channels = code[code.index("struct FixedWheels"):code.index("void seatPassengers(")]
        functions = math.read_text("latin1")
        functions = functions[functions.index("inline float32\ninterpolateScalar"):functions.index("struct LocalPose")]
        fixture = STUBS + "namespace rw {\n" + functions + "}\n" + channels + PROBE
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / ("wheels.exe" if os.name == "nt" else "wheels")
            subprocess.run([compiler, "-std=c++17", "-x", "c++", "-", "-o", str(exe)],
                           cwd=work, input=fixture.encode(), check=True)
            env = os.environ.copy()
            env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
            subprocess.run([exe], cwd=work, env=env, check=True)


STUBS = r"""
#include <cassert>
#include <cmath>
#define ARRAY_SIZE(array) (sizeof(array)/sizeof(array[0]))
using int32 = int;
using float32 = float;
using CMatrix = int;
constexpr float TWOPI = 6.28318530718f;
constexpr int NUMVEHICLES = 1;
enum Action { Capture, Present, Restore };
int Min(int a, int b) { return a < b ? a : b; }
struct CVehicle {
    bool car = true;
    bool IsCar() { return car; }
    bool IsBike() { return !car; }
    float m_fSteerAngle = 0;
};
struct CBike : CVehicle {
    float m_aWheelRotation[2]{}, m_aWheelPosition[2]{}, m_fWheelAngle = 0, m_fLeanLRAngle = 0;
    bool bLeanMatrixClean = true;
    CMatrix m_leanMatrix = 17;
};
struct CAutomobile : CVehicle {
    float m_aWheelRotation[4]{}, m_aWheelPosition[4]{};
    bool rotor = false;
    bool IsRealHeli() { return rotor; }
};
bool rncFixedWheels;
int advances;
void rncAdvanceWheels(CBike *bike) { ++advances; bike->m_aWheelRotation[1] += 2; }
struct FixedTarget { CVehicle *root; };
FixedTarget target(CVehicle *v, int32&) { return {v}; }
struct History {
    CVehicle *last = nullptr;
    bool paired = false, applied = false;
    void capture(FixedTarget live, bool cut) {
        paired = !cut && last && last == live.root;
        last = live.root;
    }
    bool apply(FixedTarget live, float) { return applied = paired && last == live.root; }
    bool restore(FixedTarget live) {
        bool ok = applied && last == live.root;
        applied = false;
        return ok;
    }
} vehicles[1];
namespace CPools {
struct Pool {
    CVehicle *slot;
    int GetSize() { return 1; }
    CVehicle *GetSlot(int) { return slot; }
} pool;
Pool *GetVehiclePool() { return &pool; }
}
"""

PROBE = r"""
int main() {
    CAutomobile car;
    CPools::pool.slot = &car;
    car.rotor = true;
    car.m_aWheelRotation[1] = TWOPI - .25f;
    visitVehicles(Capture, false, 0);
    car.m_aWheelRotation[0] = -4 * TWOPI;
    car.m_aWheelRotation[1] = .25f;
    car.m_aWheelPosition[2] = 2;
    car.m_fSteerAngle = .8f;
    visitVehicles(Capture, false, 0);
    visitVehicles(Present, false, .5f);
    assert(rncFixedWheels && car.m_aWheelRotation[0] == -2 * TWOPI);
    assert(std::fabs(car.m_aWheelRotation[1] - TWOPI) < .00001f);
    assert(car.m_aWheelPosition[2] == 1 && car.m_fSteerAngle == .4f);
    visitVehicles(Restore, false, 0);
    assert(!rncFixedWheels && car.m_aWheelRotation[1] == .25f && car.m_fSteerAngle == .8f);
    CBike bike;
    bike.car = false;
    CPools::pool.slot = &bike;
    visitVehicles(Capture, false, 0);
    bike.m_fWheelAngle = .4f;
    bike.m_fLeanLRAngle = 1;
    visitVehicles(Capture, false, 0);
    for (int i = 0; i < 10; ++i) {
        visitVehicles(Present, false, .25f);
        assert(!bike.bLeanMatrixClean && bike.m_aWheelRotation[1] == 2.5f);
        assert(bike.m_fWheelAngle == .1f && bike.m_fLeanLRAngle == .25f);
        bike.m_leanMatrix = 9;
        visitVehicles(Restore, false, 0);
        assert(bike.bLeanMatrixClean && bike.m_leanMatrix == 17 && bike.m_aWheelRotation[1] == 4);
    }
    assert(advances == 2);
    visitVehicles(Capture, true, 0);
    visitVehicles(Present, false, .5f);
    assert(bike.m_aWheelRotation[1] == 6);
    visitVehicles(Restore, false, 0);
    visitVehicles(Capture, false, 0);
    visitVehicles(Present, false, .5f);
    CPools::pool.slot = &car;
    visitVehicles(Restore, false, 0);
    assert(car.m_fSteerAngle == .8f);
}
"""

if __name__ == "__main__":
    unittest.main()
