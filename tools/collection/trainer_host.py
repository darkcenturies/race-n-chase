"""Bind the two collection engines to the separately shipped trainer service."""
from pathlib import Path
import shutil

from tools.collection.build import SOURCE

ROOT = SOURCE.parents[1]


def bind(source, vice):
    extras = source / "src/extras"
    shutil.copyfile(SOURCE / "CollectionTrainer.inc", extras / "CollectionTrainer.inc")
    adapter = ROOT / "src/mod_api"
    names = ["TrainerHost.cpp", "TrainerHost.h"]
    if vice:
        names += ["TrainerCanvasHost.cpp", "TrainerCanvasHost.h", "TrainerService.h",
                  "CharacterService.h", "DarkelMissionService.h", "DarkelWeaponService.h",
                  "DarkelService.h", "MissionFlowService.h", "TutorialService.h"]
        for name in ("VcTrainerNative.cpp", "VcTrainerNative.h", "VcTrainerCatalog.h"):
            shutil.copyfile(SOURCE.parent / "editions" / name, extras / name)
        (extras / "debugmenu.cpp").write_text("// The trainer host owns the native command registry.\n")
        main = source / "src/core/main.cpp"
        text = main.read_text(encoding="latin-1")
        draw = "#ifdef DEBUGMENU\n\tDebugMenuRender();\n#endif\n"
        end = "\tCHud::DrawAfterFade();\n\tCFont::DrawFonts();\n\tCCredits::Render();\n"
        if text.count(draw) != 1 or text.count(end) != 1:
            raise ValueError("Unexpected reVC frame layout for the trainer.")
        main.write_text(text.replace(draw, "").replace(end, end + draw), encoding="latin-1")
        win = source / "src/skel/win/win.cpp"
        text = win.read_text(encoding="latin-1")
        entry = "psMouseSetPos(RwV2d *pos)\n{"
        if text.count(entry) != 1:
            raise ValueError("Unexpected reVC cursor entry point.")
        win.write_text('#include "TrainerHost.h"\n' + text.replace(entry, entry +
                       "\n\tif (Re3TrainerIsOpen()) return;"), encoding="latin-1")
        wanted = source / "src/core/Wanted.cpp"
        text = wanted.read_text(encoding="latin-1")
        cap = "if (m_nChaos > nMaximumWantedLevel)\n\t\tm_nChaos = nMaximumWantedLevel;"
        if text.count(cap) != 1:
            raise ValueError("Unexpected reVC wanted cap.")
        wanted.write_text('#include "TrainerHost.h"\n' + text.replace(cap,
            "const int trainerCap = Re3TrainerWantedCap(this, nMaximumWantedLevel);\n"
            "\tif (m_nChaos > trainerCap) m_nChaos = trainerCap;"), encoding="latin-1")
    for name in names:
        shutil.copyfile(adapter / name, extras / name)
    with (source / "src/CMakeLists.txt").open("a", encoding="ascii") as cmake:
        flags = "COLLECTION_EXTERNAL_TRAINER" + (" VICE_CITY_TRAINER" if vice else "")
        cmake.write(f"\ntarget_compile_definitions(${{EXECUTABLE}} PRIVATE {flags})\n")
