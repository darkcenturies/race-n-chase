"""Build the standalone native mods outside the engine source glob."""
import json
from pathlib import Path
import shutil

SOURCE = Path(__file__).with_name("native")
MODULES = json.loads((SOURCE / "modules.json").read_bytes())
MODULES.update(json.loads((SOURCE / "extra.json").read_bytes()))
MODULES.update(json.loads((SOURCE / "inner.json").read_bytes()))
PAYLOADS = {f"modloader/{folder}/{stem}.asi": component
            for stem, (folder, component) in MODULES.items()}


def install(engine):
    from .plugin_hooks import patch
    native = engine / "plugins"
    shutil.copytree(SOURCE, native)
    src = engine / "src"
    for name in ("RncPlugin.cpp", "RncPlugin.h"):
        (native / name).rename(src / "core" / name)
    rows = (f'    {{"{stem}", "{component}", L"modloader/{folder}/{stem}.asi"}},\n'
            for stem, (folder, component) in MODULES.items())
    (src / "core/RncPlugins.inc").write_text("".join(rows), encoding="utf-8")
    cmake = src / "CMakeLists.txt"
    with cmake.open("a", encoding="utf-8") as f:
        f.write("""
# These libraries are loaded from their own mod directories. They must
# neither be linked into re3 nor statically link a second RenderWare.
foreach(mod IN ITEMS """ + " ".join(MODULES) + """)
    add_library(${mod} MODULE "../plugins/${mod}.cpp")
    set_target_properties(${mod} PROPERTIES SUFFIX ".asi" PREFIX "" CXX_STANDARD 17)
    target_compile_definitions(${mod} PRIVATE RNC_PLUGIN_NAME="${mod}"
        $<TARGET_PROPERTY:re3,COMPILE_DEFINITIONS>)
    target_include_directories(${mod} PRIVATE
        $<TARGET_PROPERTY:re3,INCLUDE_DIRECTORIES>)
    add_dependencies(re3 ${mod})
endforeach()
target_sources(DarkelMissions PRIVATE ../plugins/DarkelJobs.cpp ../plugins/DarkelScenes.cpp)
target_sources(Appearance PRIVATE ../plugins/OutfitPreview.cpp)
""")
    patch(src)
    from .extra_hooks import patch_extra
    patch_extra(src)
    from .inner_hooks import patch as patch_inner
    patch_inner(src)
