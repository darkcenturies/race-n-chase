"""Use the existing GTA 2000 Mod Configuration rows in both pinned frontends."""

from pathlib import Path
import shutil


TOOLS = Path(__file__).parent
ROOT = TOOLS.parents[1]


def patch(source, vice):
    core = source / "src/core"
    renderer = source / "src/renderer/Antennas.cpp"
    text = renderer.read_text(encoding="latin-1")
    anchor = 'PUSH_RENDERGROUP("CAntennas::Render");'
    begin = text.index(anchor)
    end = text.index("POP_RENDERGROUP()", begin)
    draw = text[begin:end].replace("i < NUMANTENNAS", "i < count").replace("aAntennas[i]", "rendered[i]")
    draw = draw.replace(anchor, anchor + """
    const bool custom = CollectionFeatures::VehicleAntennas();
    if (custom) UpdateVehicleWhips();
    else if (!whips.empty()) { whips.clear(); springs.clear(); }
    const int count = custom ? int(whips.size()) : int(NUMANTENNAS);
    CAntenna* rendered = custom ? whips.data() : aAntennas;""")
    text = (text[:begin] + draw + text[end:]).replace('#include "Antennas.h"',
            '#include "Antennas.h"\n' + ('#define COLLECTION_ANTENNAS_VICE\n' if vice else '') +
            '#include "CollectionVehicleWhips.inc"')
    renderer.write_text(text, encoding="latin-1")
    shutil.copyfile(TOOLS / "CollectionVehicleWhips.inc", renderer.parent / "CollectionVehicleWhips.inc")
    module = source / "mod-menu"
    module.mkdir(exist_ok=True)
    shutil.copyfile(TOOLS / "ModLoaderMenu.cpp", module / "ModLoaderMenu.cpp")
    for item in (
        TOOLS / "ModLoaderMenu.h",
        TOOLS / "CollectionModMenu.cpp", TOOLS / "CollectionModMenu.h",
        ROOT / "src/val/ModConfigurationRows.inc",
        *(ROOT / "src/mod_api" / name for name in ("SettingsService.h", "MenuService.h", "ModListScroll.h", "CollectionProfile.h")),
    ):
        shutil.copyfile(item, core / item.name)
    if not vice:
        # Extended declares these two reserved page IDs without matching rows.
        # Keep gamepad, first-person and profile pages at their enum indices.
        screens = core / "MenuScreensCustom.cpp"
        rows = screens.read_text(encoding="latin-1")
        for flag, page, anchor in (
            ("CUSTOM_FRONTEND_OPTIONS", "MENUPAGE_ENHANCEMENTS", "#ifdef EX_CONTROL // Menu\n\t// MENUPAGE_GAMEPAD_SETTINGS"),
            ("EX_PHOTO_MODE", "MENUPAGE_PHOTO_MODE", '   {"VF_PROF",'),
        ):
            if rows.count(anchor) != 1 or f"// {page}" in rows:
                raise ValueError(f"Check the pinned screen table for {page}.")
            slot = f'#ifdef {flag}\n\t{{ "", MENUPAGE_NONE, MENUPAGE_NONE, nil, nil }}, // {page}\n#endif\n'
            rows = rows.replace(anchor, slot + anchor)
        screens.write_bytes(rows.encode("latin-1"))
        shutil.copyfile(TOOLS / "CollectionPixelOptions.inc", core / "CollectionPixelOptions.inc")
        shutil.copyfile(TOOLS / "CollectionList.inc", core / "CollectionList.inc")
    for relative, anchor, code in (
        ("core/re3.cpp", "CustomFrontendOptionsPopulate(void)\n{", "CollectionModMenu::Install();"),
        ("core/Frontend.cpp", "CMenuManager::Process(void)\n{",
         "if (m_bMenuActive) CollectionModMenu::Scroll(m_nCurrScreen);"),
        ("text/Text.cpp", "CText::Get(const char *key)\n{",
         "if (auto* text = CollectionModMenu::Text(key)) return text;"),
    ):
        path = source / "src" / relative
        data = path.read_bytes().replace(b"\r\n", b"\n")
        key = anchor.encode("ascii")
        if data.count(key) != 1:
            raise ValueError(f"{relative} no longer matches the pinned frontend.")
        data = data.replace(b'#include "common.h"', b'#include "common.h"\n#include "CollectionModMenu.h"', 1)
        path.write_bytes(data.replace(key, key + b"\n\t" + code.encode("ascii"), 1))
    frontend = core / "Frontend.cpp"
    data = frontend.read_bytes()
    # Set the text colour in the foreground pass, leaving shadows and input alone.
    if vice:
        anchors = (b"\t" * 5 + b"if (leftText) {",)
        condition = b""
    else:
        anchors = (
            b"\t" * 4 + b"CFont::PrintString(itemX, itemY, leftText);",
            b"\t" * 5 + b"CFont::PrintString(MENU_X_RIGHT_ALIGNED(columnWidth - textLayer), itemY, rightText);",
        )
        condition = b"textLayer == 1 && "
    for anchor in anchors:
        indent = anchor[:len(anchor) - len(anchor.lstrip())]
        if data.count(anchor) != 1:
            raise ValueError("The pinned frontend no longer matches the mod row drawing code.")
        code = (indent + b"if (" + condition +
                b"CollectionModMenu::IsOffRow(m_nCurrScreen, aScreens[m_nCurrScreen].m_aEntries[i].m_EntryName)) {\n" +
                indent + b"\tconst uint8 gray = i == m_nCurrOption ? 196 : 154;\n" +
                indent + b"\tCFont::SetColor(CRGBA(gray, gray, gray, FadeIn(255)));\n" + indent + b"}\n")
        data = data.replace(anchor, code + anchor, 1)
    frontend.write_bytes(data)
    frontend = core / "Frontend.h"
    data = frontend.read_bytes().replace(b"\r\n", b"\n")
    key = b"\tMENUPAGES\n"
    if data.count(key) != 1:
        raise ValueError("The pinned frontend no longer has the expected screen count.")
    frontend.write_bytes(data.replace(key, b"\tMENUPAGES = " +
        (b"MENUPAGE_OUTRO" if vice else b"MENUPAGE_UNK") + b" + 4\n", 1))
    with (source / "src/CMakeLists.txt").open("a", encoding="ascii") as cmake:
        cmake.write("""
add_library(ModLoaderMenu SHARED ../mod-menu/ModLoaderMenu.cpp)
target_include_directories(ModLoaderMenu PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/core")
target_compile_features(ModLoaderMenu PRIVATE cxx_std_17)
add_dependencies(${EXECUTABLE} ModLoaderMenu)
""")
        cmake.write("\ntarget_compile_features(${EXECUTABLE} PRIVATE cxx_std_17)\n")
        if vice:
            cmake.write("target_compile_definitions(${EXECUTABLE} PRIVATE COLLECTION_MENU_VICE)\n")
