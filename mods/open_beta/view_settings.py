"""Use the standalone Display menu's native settings persistence."""
from .plugin_hooks import edit


# Draw distance, vehicle range, pedestrian range, full-map building LOD.
# Private packs extend this table when composing their standalone build.
DISPLAY_DEFAULTS = {
    "GTA III Beta": (0.8, 1.0, 1.0, True),
    "GTA III Beta Story": (0.8, 1.0, 1.0, True),
}


def display_defaults():
    cases = []
    for profile, (draw, vehicle, ped, skyline) in DISPLAY_DEFAULTS.items():
        cases.append(f'''    if (!strcmp(profile, "{profile}")) {{
        Re3View = Re3ViewSettings{{{vehicle}f, {ped}f, {int(skyline)}}};
        return {draw}f;
    }}''')
    return '''float Re3ResetDisplayRanges()
{
    char profile[128] = {};
    if (GetEnvironmentVariableA("RNC_MOD_PROFILE", profile, sizeof(profile)) >= sizeof(profile))
        profile[0] = 0;
''' + "\n".join(cases) + '''
    Re3View = Re3ViewSettings{};
    return 1.8f;
}

'''


def install_view_settings(src):
    # Keep translations and campaign labels ahead of the English fallback.
    # Retail GXT lacks the standalone Display controls even with no mods.
    anchor = '!std::strcmp(key,"FEM_NON") ||'
    edit(src / "extras/TextHost.cpp",
         (anchor, '''!std::strcmp(key,"FEM_PED") || !std::strcmp(key,"FEM_CAR") ||
        !std::strcmp(key,"FM_VSPD") || !std::strcmp(key,"FM_PSPD") ||
        !std::strcmp(key,"FM_SKYL") || !std::strcmp(key,"FEM_CSB") ||
        !std::strcmp(key,"FM_CBLR") || !std::strcmp(key,"FM_CSTP") ||
        ''' + anchor))
    menu = src / "core/MenuScreensCustom.cpp"
    # The standalone build enables GRAPHICS_MENU_OPTIONS. Its Display page
    # has room for these controls and uses RestoreDefDisplay.
    marker = "\t\tDENSITY_SLIDERS\n\t\tCUTSCENE_BORDERS_TOGGLE"
    edit(menu,
         ('#include "Renderer.h"', '#include "Renderer.h"\n#include "SpatialHost.h"\nfloat Re3ResetDisplayRanges();'),
         (marker, '''\t\tDENSITY_SLIDERS
        MENUACTION_CFO_SLIDER, "FM_VSPD", { new CCFOSlider(&Re3View.vehicleRange, "Display", "VehicleSpawnRange", 1.f, 3.f, nil) },
        MENUACTION_CFO_SLIDER, "FM_PSPD", { new CCFOSlider(&Re3View.pedRange, "Display", "PedSpawnRange", 1.f, 3.f, nil) },
        MENUACTION_CFO_SELECT, "FM_SKYL", { new CCFOSelect(&Re3View.fullMapLod, "Display", "FullMapLOD", off_on, 2, false) },
\t\tCUTSCENE_BORDERS_TOGGLE'''),
         ("CMenuManager::m_PrefsLOD = 1.2f;\n\t\tCRenderer::ms_lodDistScale = 1.2f;",
          "CMenuManager::m_PrefsLOD = CRenderer::ms_lodDistScale = Re3ResetDisplayRanges();"))
    anchor = "// Fetched in above block, but needs evaluation"
    edit(src / "core/re3.cpp",
         ('#include "common.h"', '#include "common.h"\n#include "SpatialHost.h"'),
         ("bool LoadINISettings()\n{", display_defaults() + """bool LoadINISettings()
{
    // Load stored values over the preset so existing preferences always win.
    CMenuManager::m_PrefsLOD = CRenderer::ms_lodDistScale = Re3ResetDisplayRanges();"""),
         (anchor, "Re3View.normalize();\n\t" + anchor))
