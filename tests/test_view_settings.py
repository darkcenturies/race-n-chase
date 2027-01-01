"""Exercise the actual standalone distance calculations without a campaign."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests.engine import staged


class ViewSettingsTest(unittest.TestCase):
    def run_view(self, checks, definitions=""):
        src = Path(__file__).resolve().parents[1] / "src"
        engine = staged()["core/re3.cpp"]
        begin = engine.index("float Re3ResetDisplayRanges()")
        defaults = engine[begin:engine.index("\n}", begin) + 2]
        fixture = r"""
bool BetaSessionDemo(bool wanted) { return wanted; }
#include "SpatialHost.h"
#include "DistanceControls.h"
#include "Re3ModApi.h"
#include <cassert>
#include <cmath>
#include <limits>
#define NOMINMAX
#include <windows.h>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept { return nullptr; }
""" + defaults + definitions + r"""
int main() {
""" + checks + "\n}\n"
        self.compile_view(src, fixture)

    @unittest.skipUnless(shutil.which("cl"), "Requires Visual C++")
    def test_classic_draw_distance(self):
        scenery = (Path(__file__).resolve().parents[1] / "src/modloader/api/SceneryHost.inc").read_text()
        start = scenery.index("static bool nativeScan;")
        scope = scenery[start:scenery.index("\n};", start) + 3]
        self.run_view(r"""
    SetEnvironmentVariableA("RNC_MOD_PROFILE", "Clean re3");
    SetEnvironmentVariableA("RNC_CLASSIC_VIEW", "1");
    assert(Re3ResetDisplayRanges()==1.8f);
    assert(Re3View.classic && !Re3View.fullMapLod);
    assert(Re3View.drawPosition(1.8f)==0.5f);
    float v = Re3View.clampDraw(-1.f);
    assert(v==0.8f);
    for (int i=0; i<=16; ++i) {
        assert(std::fabs(Re3View.drawPosition(v)-i/16.f)<1e-6f);
        if (i==8) assert(v==1.8f);
        v = Re3View.stepDraw(v,1,16);
    }
    assert(std::fabs(300.f*v-540.f*100.f/70.f)<0.001f);
    assert(v==Re3View.clampDraw(2.571429f));
    Re3SpatialSync();
    assert(!Re3View.fullMapLod && Gta2kVehicleDistance(40)==40 && Gta2kPedDistance(40)==40);
    assert(Re3NativeBuildingLod && Re3ModelLodDistance(-35)==-35 && Re3ModelLodDistance(35)==35);
    assert(!nativeScan);
    {
        NativeScanScope outer;
        assert(nativeScan);
        registered = true;
        { NativeScanScope nested; assert(!nativeScan); }
        assert(nativeScan);
    }
    assert(!nativeScan);
    { NativeScanScope withCampaign; assert(!nativeScan); }
    registered = false;
    enabled = true;
    { NativeScanScope withScenery; assert(!nativeScan); }
    enabled = false;
    Re3View.fullMapLod = 1;
    { NativeScanScope withSkyline; assert(!nativeScan); }
    for (int i=16; i>=0; --i) {
        if (i==8) assert(v==1.8f);
        assert(std::fabs(Re3View.drawPosition(v)-i/16.f)<1e-6f);
        v = Re3View.stepDraw(v,-1,16);
    }
    assert(v==0.8f && Re3View.fullMapLod);
    assert(Re3View.clampDraw(std::numeric_limits<float>::quiet_NaN())==1.8f);
    assert(Re3ResetDisplayRanges()==1.8f && !Re3View.fullMapLod);
    SetEnvironmentVariableA("RNC_CLASSIC_VIEW", nullptr);
    assert(Re3ResetDisplayRanges()==1.8f && !Re3View.classic);
    Re3SpatialSync();
    assert(!Re3NativeBuildingLod);
    Re3View.fullMapLod = 0;
    { NativeScanScope unrelated; assert(!nativeScan); }
""", r"""
static bool enabled, registered;
bool Re3CampaignProviderAbsent() { return !registered; }
""" + scope)

    @unittest.skipUnless(shutil.which("cl"), "Requires Visual C++")
    def test_population_ranges_are_independent(self):
        self.run_view(r"""
    SetEnvironmentVariableA("RNC_MOD_PROFILE", "GTA III Beta");
    Re3View = {2.f, 3.f, 0};
    assert(Re3ResetDisplayRanges()==0.8f);
    assert(Re3View.vehicleRange==1 && Re3View.pedRange==1 && Re3View.fullMapLod);
    SetEnvironmentVariableA("RNC_MOD_PROFILE", "GTA III Beta Story");
    assert(Re3ResetDisplayRanges()==0.8f);
    SetEnvironmentVariableA("RNC_MOD_PROFILE", "Clean re3");
    assert(Re3ResetDisplayRanges()==1.8f);
    Re3SpatialSync();
    assert(Re3View.fullMapLod && Gta2kVehicleDistance(40)==40 && Gta2kPedDistance(40)==40);
    Re3View = {2.5f, 1.5f, 0};
    Re3View.normalize();
    Re3SpatialSync();
    assert(!Re3View.fullMapLod && Gta2kVehicleDistance(40)==100 && Gta2kPedDistance(40)==60);
    assert(Gta2kVehicleVisibleDistance(-40)==-100 && Gta2kPedVisibleDistance(-40)==-60);
    assert(Gta2kVehicleLodDistance(40)==40 && Gta2kPedLodDistance(40)==40);
    assert(Gta2kBuildingLodDistance(40)==40 && Gta2kShadowDistance(40)==40);
    Re3View = {9.f, std::numeric_limits<float>::quiet_NaN(), 1};
    Re3View.normalize();
    Re3SpatialSync();
    assert(Gta2kVehicleDistance(40)==120 && Gta2kPedDistance(40)==40);
    Re3View = {};
    Re3SpatialSync();
    assert(Re3View.fullMapLod && Gta2kVehicleDistance(40)==40 && Gta2kPedDistance(40)==40);
""")

    def compile_view(self, src, fixture):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            (folder / "test.cpp").write_text(fixture, encoding="ascii")
            subprocess.run(["cl", "/nologo", "/EHsc", "/std:c++17",
                            "/I", src / "modloader/services", "/I", src / "engine/shared",
                            "/I", src / "engine/integration", "/I", src / "engine",
                            "/I", src / "modloader/api", "test.cpp", src / "engine/SpatialHost.cpp"], cwd=folder, check=True)
            subprocess.run([folder / "test.exe"], cwd=folder, check=True)
