"""Exercise the actual standalone distance calculations without a campaign."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class ViewSettingsTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("cl"), "Requires Visual C++")
    def test_population_ranges_are_independent(self):
        src = Path(__file__).resolve().parents[1] / "src"
        fixture = r"""
#include "SpatialHost.h"
#include "DistanceControls.h"
#include "Re3ModApi.h"
#include <cassert>
#include <limits>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept { return nullptr; }
int main() {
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
}
"""
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            (folder / "test.cpp").write_text(fixture, encoding="ascii")
            subprocess.run(["cl", "/nologo", "/EHsc", "/std:c++17",
                            "/I", src / "mod_api", "/I", src / "source",
                            "test.cpp", src / "mod_api/SpatialHost.cpp"], cwd=folder, check=True)
            subprocess.run([folder / "test.exe"], cwd=folder, check=True)
