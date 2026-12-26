"""Native tests for the first-person handling, arm solver and animation time carry."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest


PROBE = r"""
#include "RncMilsimAnimations.h"
#include "MilsimHandling.h"
#include <cassert>
#include <cmath>
#include <initializer_list>

void cadence(int fps, float start, float end, float event, int expected)
{
    float time = event - .015f;
    float dt = 1.f / fps;
    int shots = 0;
    bool wrapped = false;
    for (int i = 0; i < fps * 12; ++i) {
        time += dt;
        float previous = RncMotion::Previous(time, dt, start, wrapped);
        if (time > event && previous <= event) ++shots;
        wrapped = time > end;
        if (wrapped) time = RncMotion::Restart(time, start, end);
    }
    assert(std::abs(shots - expected) <= 1);
}

int main()
{
    RncHandling::Magazines mags;
    assert(mags.exchange(22, 82, 30) == 30);
    assert(mags.exchange(16, 68, 30) == 30);
    assert(mags.exchange(0, 38, 30) == 22);
    assert(mags.exchange(5, 21, 30) == 16);
    assert(mags.exchange(0, 5, 30) == 5);
    assert(mags.reserve == 0);
    RncHandling::Trigger trigger;
    for (int i = 0; i < 10; ++i) {
        assert(trigger.permits(RncHandling::Single) == (i == 0));
        assert(trigger.permits(RncHandling::Burst) == (i < 3));
        assert(trigger.permits(RncHandling::Automatic));
        ++trigger.fired;
    }
    trigger.release();
    assert(trigger.permits(RncHandling::Single));
    for (int fps : {30, 60, 120, 144}) {
        RncHandling::Recoil kick;
        kick.shot(.031f, 6);
        float pitch = 0, yaw = 0;
        for (int i = 0; i < fps / 2; ++i) kick.step(pitch, yaw, 1.f / fps);
        assert(std::abs(pitch - .031f * std::exp(-3.f)) < 1e-6f);
        assert(yaw > 0);
        pitch -= .1f;
        for (int i = 0; i < fps * 2; ++i) kick.step(pitch, yaw, 1.f / fps);
        assert(std::abs(pitch + .1f) < 1e-6f && std::abs(yaw) < 1e-6f);
    }
    for (int fps : {25, 30, 50, 60, 90, 120, 144}) {
        cadence(fps, .4f, .5f, .4f, 120);
        cadence(fps, .4f, .48f, .4f, 150);
        cadence(fps, 8.f/30, 11.f/30, 9.f/30, 120);
        cadence(fps, 7.f/30, 43.f/30, 12.f/30, 10);
    }
    assert(RncMotion::Restart(.9f, .4f, .5f) == .4f);
    RncMotion::Elbow e;
    assert(!RncMotion::Solve(.2f, .2f, 0.f, e));
    assert(!RncMotion::Solve(0.f, .2f, .5f, e));
    for (float distance : {.01f,.16f,.32f,.48f,.64f,.9f}) {
        for (float upper : {.25f,.31f}) {
            float lower = .27f;
            assert(RncMotion::Solve(upper, lower, distance, e));
            assert(e.distance < upper + lower && e.distance > std::abs(upper - lower));
            assert(e.radiusSquared > 0.f);
            assert(std::abs(std::hypot(e.axial, std::sqrt(e.radiusSquared)) - upper) < 1e-5f);
            assert(std::abs(std::hypot(e.distance-e.axial, std::sqrt(e.radiusSquared)) - lower) < 1e-5f);
        }
    }
}
"""


class MilsimAnimationTest(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Windows native engine")
    def test_motion(self):
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if not vswhere.is_file():
            self.skipTest("Visual Studio discovery unavailable")
        flags = subprocess.CREATE_NO_WINDOW
        setup = subprocess.check_output([vswhere, "-latest", "-products", "*", "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-find", r"VC\Auxiliary\Build\vcvars64.bat"],
            text=True, creationflags=flags).strip()
        if not setup:
            self.skipTest("C++ tools unavailable")
        includes = Path(__file__).resolve().parents[1] / "tools/collection"
        with TemporaryDirectory() as temp:
            path = Path(temp)
            (path / "probe.cpp").write_text(PROBE, encoding="ascii")
            cmd = f'call "{setup}" >nul && cl /nologo /EHsc /std:c++17 /I"{includes}" probe.cpp'
            compile_result = subprocess.run(cmd, capture_output=True, text=True, cwd=path, shell=True, creationflags=flags)
            self.assertEqual(compile_result.returncode, 0, compile_result.stdout + compile_result.stderr)
            subprocess.run([path / "probe.exe"], check=True, cwd=path, creationflags=flags)
