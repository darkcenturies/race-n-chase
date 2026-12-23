"""Install the optional Beta gang sets and prepare native run and light options."""
import argparse
from pathlib import Path
import struct
from tools.collection import e3_weather

NATIVE = {
    "beta-gang-sprint": ("Pedestrians", "GTA III Gang Sprint"),
    "beta-no-light-streaks": ("Effects", "No Light Streaks"),
}
# The stock model slots and movement groups remain authoritative.
PAIRS = {
    "beta-mafia": ("Early Mafia", 1, ({"mafia", "shoes", "suit3"},) * 2),
    "beta-zaibatsu": ("Zaibatsu", 3, (
        {"pantschain", "shoes", "tattoo2", "triad8bit"},
        {"pantschain", "shoes", "tattoo2", "triad8bit", "triad_newface"})),
    "beta-diablos": ("Early Diablos", 5, (
        {"diablo4", "diablo_jacket", "diablo_pants", "khaki_pants_bot", "sneaks"},
        {"diablo4", "diablo5", "diablo_jacket", "diablo_pants", "khaki_pants_bot", "sneaks"})),
    "beta-colombians": ("Early Colombians", 11, ({"columbian2"}, {"columbian"})),
}


def patch(engine):
    def edit(path, old, new):
        target = engine / "src" / path
        raw = target.read_bytes()
        nl = b"\r\n" if b"\r\n" in raw else b"\n"
        old, new = (s.encode().replace(b"\n", nl) for s in (old, new))
        if raw.count(old) != 1:
            raise ValueError(f"Unexpected source in {target}")
        target.write_bytes(raw.replace(old, new))

    # Change only the run slot. The separate sprint slot stays at native speed.
    edit("animation/AnimManager.cpp", "// Create all assoc groups", """// Share the player's sprint keys without changing any PED or IDE assignment.
    if (CollectionFeatures::Component("beta-gang-sprint", false)) {
        aGang1Animations[ANIM_STD_RUN] = aPlayerAnimations[ANIM_STD_RUNFAST];
        aGang2Animations[ANIM_STD_RUN] = aPlayerAnimations[ANIM_STD_RUNFAST];
    }

    // Create all assoc groups""")
    # Use the blended cycle duration instead of changing the per-ped speed.
    # This preserves random pace and avoids scaling a leader's speed twice.
    edit("animation/RpAnimBlend.cpp", '#include "GripHost.h"',
         '#include "CollectionFeatures.h"\n#include "GripHost.h"')
    edit("animation/RpAnimBlend.cpp",
         "totalLength += assoc->hierarchy->totalLength/assoc->speed * assoc->blendAmount;",
         """static const bool betaGangSprint = CollectionFeatures::Component("beta-gang-sprint", false);
                float cycle = assoc->hierarchy->totalLength;
                if (betaGangSprint && assoc->animId == ANIM_STD_RUN &&
                    !CGeneral::faststricmp(assoc->hierarchy->name, "sprint_civi")) {
                    // Native III root velocities, run_gang1 / sprint_civi.
                    constexpr float rate = 5.87775678f / 9.45615602f;
                    cycle /= rate;
                }
                totalLength += cycle / assoc->speed * assoc->blendAmount;""")
    # Preserve the source flag even for fading lights. A menu change takes
    # effect at the next draw without waiting for a fresh registration.
    edit("renderer/Coronas.cpp", "// streaks\n\tfor(i = 0; i < NUMCORONAS; i++){",
         """// streaks
    const bool noLightStreaks = BetaNoLightStreaks();
    for(i = 0; !noLightStreaks && i < NUMCORONAS; i++){""")
    edit("renderer/Coronas.cpp", "static RwIm2DVertex vertexbufferX[2];",
         """bool BetaNoLightStreaks()
{
    return CollectionFeatures::Component("beta-no-light-streaks", false);
}

static RwIm2DVertex vertexbufferX[2];""")


def resource(data, kind):
    # Loose files from the Alpha IMG can still contain sector padding.
    tag, size = struct.unpack_from("<II", data)
    if tag != kind or size + 12 > len(data):
        raise ValueError("Invalid RenderWare resource")
    return data[:size + 12]


def select_textures(data, wanted):
    """Preserve native PC texture chunks, including palettes and mipmaps."""
    from tools.build_assets import dictionary, txd
    version, textures = dictionary(resource(data, 0x16))
    missing = wanted - textures.keys()
    if missing:
        raise ValueError(f"Missing textures {missing}")
    return txd(version, [raw for name, (_, raw) in textures.items() if name in wanted])


def install(root):
    root = Path(root).resolve()
    profiles = list(e3_weather.profiles(root, set()))
    mods = root / "modloader"
    target = mods / e3_weather.EDITION
    alpha = mods / "GTA III Alpha"
    actors = alpha / "Alpha Pedestrians/Alpha Pedestrian Models/files/models/gta3d.img"
    textures = (alpha / "Alpha Portland World/files/models/peds.txd").read_bytes()
    writes = {}

    def add(key, category, name, layout):
        folder = target / name
        enabled = 'false' if key == 'beta-mafia' else 'true'
        xml = (f'<mod schema="1" id="{key}" name="{name}" category="{category}" '
               f'engines="re3" {layout} defaultEnabled="{enabled}" />\n')
        writes[folder / "mod.xml"] = xml.encode()
        return folder / "files"

    for key, (category, name) in NATIVE.items():
        add(key, category, name, f'feature="{key}"')
    for key, (name, first, pair) in PAIRS.items():
        folder = add(key, "Pedestrians", name, 'layout="replacements"')
        for index, required in enumerate(pair, first):
            stem = f"gang{index:02}"
            model = resource((actors / (stem + ".dff")).read_bytes(), 0x10)
            for texture in required:
                if texture.encode() + b"\0" not in model.lower():
                    raise ValueError(f"{stem} missing expected material {texture}")
            writes[folder / (stem + ".dff")] = model
            local = actors / (stem + ".txd")
            writes[folder / (stem + ".txd")] = select_textures(
                local.read_bytes() if local.exists() else textures, required)
    for path, data in writes.items():
        if path.exists() and path.read_bytes() != data:
            if path == target / "Early Mafia/mod.xml" and path.read_bytes() == data.replace(
                    b'defaultEnabled="false"', b'defaultEnabled="true"'):
                continue
            raise ValueError(f"Existing custom content at {path}")
    for path, data in writes.items():
        if not path.exists():
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open("xb") as file:
                file.write(data)
        elif path == target / "Early Mafia/mod.xml" and path.read_bytes() != data:
            path.write_bytes(data)
    for profile in profiles:
        e3_weather.enable(profile, [*NATIVE, *(key for key in PAIRS if key != 'beta-mafia')])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
