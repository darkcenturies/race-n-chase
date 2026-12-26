"""Use the standalone Display menu's native settings persistence."""
from .plugin_hooks import edit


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
    reset = "void RestoreDefDisplay(int8 action) {\n\tif (action != FEOPTION_ACTION_SELECT)\n\t\treturn;"
    edit(menu,
         ('#include "Renderer.h"', '#include "Renderer.h"\n#include "SpatialHost.h"'),
         (marker, '''\t\tDENSITY_SLIDERS
        MENUACTION_CFO_SLIDER, "FM_VSPD", { new CCFOSlider(&Re3View.vehicleRange, "Display", "VehicleSpawnRange", 1.f, 3.f, nil) },
        MENUACTION_CFO_SLIDER, "FM_PSPD", { new CCFOSlider(&Re3View.pedRange, "Display", "PedSpawnRange", 1.f, 3.f, nil) },
        MENUACTION_CFO_SELECT, "FM_SKYL", { new CCFOSelect(&Re3View.fullMapLod, "Display", "FullMapLOD", off_on, 2, false) },
\t\tCUTSCENE_BORDERS_TOGGLE'''),
         (reset, reset + "\n    Re3View = Re3ViewSettings{};"))
    anchor = "// Fetched in above block, but needs evaluation"
    edit(src / "core/re3.cpp",
         ('#include "common.h"', '#include "common.h"\n#include "SpatialHost.h"'),
         (anchor, "Re3View.normalize();\n\t" + anchor))
