"""Install the live staged map adapter into the prepared III source."""
from pathlib import Path


def _once(source: str, original: str, replacement: str) -> str:
    if source.count(original) != 1:
        raise ValueError(f"Unexpected live-placement engine anchor {original!r}")
    return source.replace(original, replacement)


def patch(engine: Path) -> None:
    core = engine / "src/core"
    files = ("FileLoader.cpp", "CollectionPortlandProps.inc", "CollectionBetaVegetation.inc", "World.cpp")
    loader, props, vegetation, world = (
        (core / name).read_text(encoding="latin-1") for name in files
    )
    marker = '#include "BetaLivePlacement.inc"'
    if marker not in loader:
        anchor = '#include "CollectionPortlandProps.inc"'
        loader = _once(loader, anchor, """namespace BetaMap {
void forget(CEntity*);
void transfer(CEntity*, CEntity*);
}
""" + anchor + "\n" + marker)
        loader = _once(loader, "if (collectPortlandProps) {",
                       "BetaMap::remember(entity, line);\n    if (collectPortlandProps) {")
        anchor = "if (!portlandEntities.empty()) portlandEntities.erase(entity);"
        props = _once(props, anchor, "BetaMap::forget(entity);\n    " + anchor)
        anchor = "if (portlandEntities.erase(oldEntity)) portlandEntities.insert(newEntity);"
        props = _once(props, anchor, "BetaMap::transfer(oldEntity, newEntity);\n    " + anchor)
        # Both IPL exclusion and on-stream mesh filtering consult this same state.
        vegetation = _once(vegetation, "bool BetaVegetation()", "bool& BetaVegetation()")
        vegetation = _once(vegetation, "static const bool enabled =", "static bool enabled =")
        anchor = "CWorld::ShutDown(void)\n{"
        world = _once(world, anchor, anchor + """
    extern void BetaLivePlacementShutdown();
    BetaLivePlacementShutdown();""")
        for path, contents in zip(files, (loader, props, vegetation, world)):
            (core / path).write_bytes(contents.encode("latin-1"))
    adapter = Path(__file__).with_name("BetaLivePlacement.inc")
    (core / adapter.name).write_bytes(adapter.read_bytes())
