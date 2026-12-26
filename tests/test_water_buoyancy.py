"""Verify the native hookup with a mock water mask and no D3D device."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.source_parametric_water import patch_boat, patch_buoyancy


ROOT = Path(__file__).resolve().parents[1]


class WaterBuoyancy(unittest.TestCase):
    def test_scoped_queries(self):
        image = b'#include "WaterLevel.h"\n'
        body = image + b'if(!CWaterLevel::GetWaterLevel(phys->GetPosition(), &level, touching)) return false;\n' \
                       b'CWaterLevel::GetWaterLevel(xWaterLevel.x, y, z, &level, true);\n'
        boat = image + b'CWaterLevel::GetWaterLevel(propellerWorld, &waterLevel, true);\n' \
                       b'\t\t\tif(propellerWorld.z-0.5f < waterLevel){}\n' \
                       b'CWaterLevel::GetWaterLevel(pos, &pos.z, true);\n' \
                       b'CWaterLevel::GetWaterLevel(pos, &pos.z, true);\n'
        self.assertEqual(patch_buoyancy(body).count(b'Re3WaterBuoyancyLevel('), 2)
        self.assertEqual(patch_boat(boat).count(b'Re3WaterBuoyancyLevel('), 3)
        with self.assertRaises(ValueError):
            patch_boat(boat.replace(b'pos.z', b'pos.w'))

    def compile_and_run(self, folder, path):
        if shutil.which("cl"):
            command = ["cl", "/nologo", "/std:c++17", "/O2", "/EHsc", "/W4", "/WX",
                       "/Feprobe.exe", "/I"+str(ROOT/"src/source"), str(path)]
        elif shutil.which("c++"):
            command = ["c++", "-std=c++17", "-O2", "-I"+str(ROOT/"src/source"), str(path), "-o", "probe.exe"]
        else:
            self.skipTest("C++17 compiler required")
        subprocess.run(command, cwd=folder, check=True)
        subprocess.run([folder/"probe.exe"], cwd=folder, check=True, timeout=30)

    def test_spectrum(self):
        with tempfile.TemporaryDirectory() as temp:
            self.compile_and_run(Path(temp), ROOT/"tests/WaterBuoyancy.cpp")

    def test_fallbacks_and_live_state(self):
        host = (ROOT/"src/mod_api/ParametricWaterHost.cpp").read_text()
        start = host.index('#ifdef RW_D3D9\nnamespace {\nstruct SwellFrame')
        end = host.index("bool Re3WaterPrepareSurface()", start)
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)/"water.cpp"
            path.write_text(r"""
#include "WaterWaveSpectrum.h"
#include <cassert>
#define RW_D3D9
#define INTEGRATED_BETA
using uint32=unsigned;
struct { bool vertex; } resources;
struct { int mode; unsigned profile; } config{-1,1};
struct Profile { float swellHeight, swellFrequency, crestCompression; };
constexpr Profile Profiles[]={{1.f,.95f,.73f}};
auto Settings(){ return config; }
unsigned clockMs=0, builds=0;
bool enabled=true, exists=true;
namespace CTimer { unsigned GetTimeInMilliseconds(){ return clockMs; } }
bool Re3PixelWaterEnabled(){return enabled;}
float WaveRadius(float){return 50.f;}
float SeaState(){++builds;return .5f;}
float ShallowAt(float,float,float,unsigned){return .3f;}
namespace CWaterLevel {
bool GetWaterLevelNoWaves(float,float,float,float* level){if(!exists)return false;*level=5.f;return true;}
bool GetWaterLevel(float,float,float,float* level,bool){*level=17.f;return true;}
}
""" + host[start:end] + r"""
int main(){
    float level=0;
    auto query=[&](){return Re3WaterBuoyancyLevel(7.f,13.f,4.f,&level,true);};
    assert(query() && level==17.f && builds==0);
    resources.vertex=true;
    enabled=false;
    config.mode=1;
    assert(query() && level==17.f && builds==0);
    enabled=true;
    config.mode=0;
    assert(query() && level==17.f && builds==0);
    config.mode=-1;
    exists=false;
    assert(!query() && builds==0);
    exists=true;
    assert(query() && builds==1);
    assert(level==5.f+gta2k::water::SurfaceRise(CurrentSwells().waves,7.f,13.f,.3f));
    const float prior=level;
    assert(query() && builds==1 && level==prior);
    enabled=false; assert(query() && level==17.f);
    enabled=true;  assert(query() && level==prior);
    clockMs=1000;
    assert(query() && builds==2 && level!=prior);
    assert(!Re3WaterBuoyancyLevel(7.f,13.f,-10.f,&level,false) && level==0);
    assert(Re3WaterBuoyancyLevel(7.f,13.f,-10.f,&level,true));
    resources.vertex=false; assert(query() && level==17.f);
}
""")
            self.compile_and_run(path.parent, path)
