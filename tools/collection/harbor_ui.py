"""Install the optional Harbor interface in the Extended III player."""
from pathlib import Path
from tools.collection.prepare_re3 import replace_once


def patch(engine):
    core = engine / "src/core"
    root = Path(__file__).resolve().parents[2]
    (core.parent / "extras/HarborInterface.cpp.in").write_bytes((root / "src/val/HarborInterface.cpp").read_bytes())
    cmake = core.parent / "CMakeLists.txt"
    with cmake.open("a", encoding="utf-8") as f:
        f.write("""
configure_file(extras/HarborInterface.cpp.in HarborInterface.cpp COPYONLY)
foreach(part harbor-menu harbor-hud)
    add_library(${part} SHARED "${CMAKE_CURRENT_BINARY_DIR}/HarborInterface.cpp")
    target_include_directories(${part} PRIVATE extras)
    target_compile_features(${part} PRIVATE cxx_std_17)
    set_target_properties(${part} PROPERTIES PREFIX "" SUFFIX ".val")
    add_dependencies(${EXECUTABLE} ${part})
endforeach()
target_compile_definitions(harbor-menu PRIVATE HARBOR_MENU)
""")
    hud = engine / "src/renderer/Hud.cpp"
    for folder, name in [(core, "HarborMenu.inc"), (hud.parent, "HarborHud.inc")]:
        (folder / name).write_bytes(Path(__file__).with_name(name).read_bytes())
    extras = engine / "src/extras"
    here = Path(__file__).parent
    for header in [here / "InterfaceHost.h", here.parents[1] / "src/mod_api/InterfaceService.h"]:
        (extras / header.name).write_bytes(header.read_bytes())
    menu = core / "Frontend.cpp"
    text = menu.read_text(encoding="latin-1")
    anchor = "void\nCMenuManager::Draw()"
    text = replace_once(text, anchor, '#include "HarborMenu.inc"\n' + anchor)
    text = replace_once(text, "    if(Re3GalleryDraw(*this))return;",
                        "    if(HarborMenu::draw(*this))return;\n    if(Re3GalleryDraw(*this))return;")
    marker = "const bool blurred = !betaPause && PauseBackdrop::Draw();"
    text = replace_once(text, marker, "const bool blurred = !betaPause && (HarborMenu::backdrop(*this) || PauseBackdrop::Draw());")
    marker = "BetaPauseRows betaRows(CollectionFeatures::UseBetaPauseOverlay() && m_nCurrScreen == MENUPAGE_PAUSE_MENU);"
    if text.count(marker) != 2:
        raise ValueError("Check pause drawing and input scopes")
    text = text.replace(marker, marker + "\n    HarborMenu::Rows harborRows(*this);")
    marker = "CollectionModMenu::NavigateList(goUp, goDown);"
    text = replace_once(text, marker, marker + "\n    harborRows.navigate(*this,goUp,goDown);")
    marker = "if (oldOption < 0) oldOption = GetPreviousPageOption();"
    text = replace_once(text, marker, marker + "\n        HarborMenu::back(m_nCurrScreen,oldScreen,oldOption);")
    menu.write_bytes(text.encode("latin-1"))
    text = hud.read_text(encoding="latin-1")
    marker = "void CHud::Draw()"
    text = replace_once(text, marker, '#include "HarborHud.inc"\n' + marker)
    marker = "const bool campaignHud=Gta2kAlphaHudDrawStatus();"
    text = replace_once(text, marker, """const bool harborHud=HarborHud::draw(Sprites,WeaponType);
        const bool campaignHud=harborHud || Gta2kAlphaHudDrawStatus();""")
    text = replace_once(text, "if(!Gta2kWantedHeadsDraw()){", "if(!harborHud && !Gta2kWantedHeadsDraw()){")
    hud.write_bytes(text.encode("latin-1"))
