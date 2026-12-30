"""Check the menu callbacks with isolated preferences and no game process."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
PROBE = r"""
#include <cassert>
#include <cstring>
#define EXTENDED_COLOURFILTER
#define EXTENDED_PIPELINES
#define PS2_ALPHA_TEST
#define MULTISAMPLING
#define NO_ISLAND_LOADING
#define EX_MISC
using int8 = signed char;
enum { FEOPTION_ACTION_SELECT = 2, MENUPAGE_DISPLAY_SETTINGS = 0, MENUPAGE_GRAPHICS_SETTINGS = 1,
       MENUACTION_CFO_SELECT = -2, MENUACTION_NOTHING = 0, AR_AUTO = 0 };
struct Select { void (*changeFunc)(int8, int8); };
struct Row { int m_Action; const char* m_EntryName; Select* m_CFOSelect = nullptr; };
struct Page { Row m_aEntries[19]; } aScreens[2];
struct CMenuManager {
    enum { ISLAND_LOADING_LOW = 0, ISLAND_LOADING_HIGH = 2 };
    static inline int m_PrefsBrightness = 12, m_PrefsFrameLimiter = 7, m_PrefsUseWideScreen = 4;
    static inline bool m_PrefsShowSubtitles = false, m_PrefsVsync = false, m_PrefsVsyncDisp = false;
    static inline float m_PrefsLOD = 1.4f;
    static inline int8 m_PrefsIslandLoading = 0;
    int m_nDisplayVideoMode = 5, m_nPrefsVideoMode = 3, m_nPrefsWindowed = 2;
    int m_nPrefsMSAALevel = 4, m_nDisplayMSAALevel = 4, saves = 0;
    bool m_bGameNotLoaded = false;
    void SaveSettings() { ++saves; }
} FrontEndMenuManager;
namespace CRenderer { float ms_lodDistScale = 1.4f; }
namespace CPostFX { enum { POSTFX_NORMAL = 2 }; int EffectSwitch = 3; bool MotionBlurOn = false; }
namespace CustomPipes {
    enum { VEHICLEPIPE_MATFX = 0 };
    int VehiclePipeSwitch = 1;
    bool RimlightEnable = false, LightmapEnable = false, GlossEnable = false;
}
bool gPS2alphaTest = true;
struct View { float vehicles, pedestrians; int lod; } Re3View{2.f, 3.f, 0};
float Re3ResetDisplayRanges() { Re3View = {1.f, 1.f, 1}; return .8f; }
int changes = 0;
void ChangeIsland(int8 before, int8 after) {
    assert(before == 0 && after == 2 && CMenuManager::m_PrefsIslandLoading == after);
    ++changes;
}
#include "ExtrasDefaults.inc"
int main() {
    auto& menu = FrontEndMenuManager;
    Select island{ChangeIsland};
    aScreens[0] = {{{1, "FED_BRI"}, {1, "FEM_LOD"}, {1, "FEM_VSC"}, {1, "FEM_FRM"},
                    {-2, "FED_MBL"}, {1, "FED_SUB"}, {1, "FED_WIS"}, {1, "FED_RES"}}};
    aScreens[1] = {{{-2, "FEM_SCF"}, {-1, "FED_AAS"}, {-2, "FEM_ISL", &island},
                    {-2, "FEM_2PR"}, {-2, "FED_CLF"}, {-2, "FED_VPL"}, {-2, "FED_PRM"},
                    {}, {-2, "FED_WLM"}}};
    for (int8 action = 0; action < 4; ++action) {
        if (action == FEOPTION_ACTION_SELECT) continue;
        RncRestoreDisplay(action);
        RncRestoreGraphics(action);
    }
    assert(menu.saves == 0 && changes == 0 && menu.m_PrefsBrightness == 12);
    RncRestoreDisplay(FEOPTION_ACTION_SELECT);
    assert(menu.saves == 1 && menu.m_PrefsBrightness == 256 && menu.m_PrefsLOD == .8f);
    assert(CRenderer::ms_lodDistScale == .8f && Re3View.vehicles == 2 && Re3View.pedestrians == 3 && !Re3View.lod);
    assert(menu.m_PrefsVsync && menu.m_PrefsVsyncDisp && !menu.m_PrefsFrameLimiter && menu.m_PrefsShowSubtitles);
    assert(menu.m_PrefsUseWideScreen == AR_AUTO && menu.m_nDisplayVideoMode == 3 && menu.m_nPrefsVideoMode == 3);
    assert(CPostFX::MotionBlurOn && CPostFX::EffectSwitch == 3 && menu.m_nPrefsMSAALevel == 4 && changes == 0);
    menu.m_PrefsBrightness = 111;
    CPostFX::MotionBlurOn = false;
    RncRestoreGraphics(FEOPTION_ACTION_SELECT);
    assert(menu.saves == 2 && changes == 1 && menu.m_nPrefsMSAALevel == 4 && menu.m_nDisplayMSAALevel == 4);
    assert(!gPS2alphaTest && CPostFX::EffectSwitch == CPostFX::POSTFX_NORMAL);
    assert(!CustomPipes::VehiclePipeSwitch && CustomPipes::RimlightEnable);
    assert(!CustomPipes::LightmapEnable && !CustomPipes::GlossEnable);
    menu.m_bGameNotLoaded = true;
    aScreens[1].m_aEntries[7] = {-2, "FED_RGL"};
    RncRestoreGraphics(FEOPTION_ACTION_SELECT);
    assert(menu.saves == 3 && changes == 1 && !menu.m_nPrefsMSAALevel && !menu.m_nDisplayMSAALevel);
    assert(CustomPipes::LightmapEnable && CustomPipes::GlossEnable);
    assert(menu.m_PrefsBrightness == 111 && !CPostFX::MotionBlurOn && menu.m_nPrefsWindowed == 2);
}
"""


class ExtrasDefaultsTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("cl"), "Requires Visual C++")
    def test_only_the_selected_page_resets_visible_rows(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work)
            (path / "probe.cpp").write_text(PROBE, encoding="ascii")
            subprocess.run(["cl", "/nologo", "/std:c++17", "/EHsc", "/W4", "/WX",
                            "/I", ROOT / "src/engine/integration", "probe.cpp"], cwd=path, check=True)
            subprocess.run([path / "probe.exe"], cwd=path, check=True)


if __name__ == "__main__":
    unittest.main()
