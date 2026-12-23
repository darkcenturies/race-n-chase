"""Linked GTA III Beta changes to native audio and streamed model materials."""
from hashlib import sha256
from pathlib import Path

from .prepare_re3 import replace_once


TITLE = "0084c631dd0f512aca0ed2f89f766fdd573611f915495f0c522ce4979651aa6e"


def magazine_title(art):
    header = b"P6\n111 96\n255\n"
    data = art.read_bytes()
    if sha256(data).hexdigest() != TITLE or not data.startswith(header) or len(data) != len(header) + 111 * 96 * 3:
        raise ValueError(f"Expected the approved 111 x 96 RGB title. Check Git LFS for {art}")
    rgb = data[len(header):]
    return "".join(",".join(map(str, rgb[i:i+48])) + ",\n" for i in range(0, len(rgb), 48))


def wheel_profile():
    # Collection beta_fire_truck.RIMLESS_WHEEL, without its asset conversion dependencies.
    RIMLESS_WHEEL = ((10, 10, 14), 20,
                     ((-.165, 0), (-.165, .45), (-.13, .50), (.13, .50), (.165, .45), (.165, 0)))

    rgb, segments, profile = RIMLESS_WHEEL
    rows = ", ".join("{%.6ff, %.6ff}" % station for station in profile)
    return (f"static constexpr int steps = {segments};\n"
            f"static constexpr float tyre[][2] = {{{rows}}};\n"
            f"static constexpr uint8 rubber[] = {{{', '.join(map(str, rgb))}}};\n")


def patch(engine, cache):
    src = engine / "src"
    art = cache / "title.ppm"
    if art.exists():
        (src / "modelinfo/BetaTitle.inc").write_text(magazine_title(art), encoding="ascii")
    (src / "modelinfo/BetaWheel.inc").write_text(wheel_profile(), encoding="ascii")
    for name in ("BetaStands.inc", "BetaYakuza.inc", "BetaPlates.inc", "BetaSpace.inc", "BetaMagazine.inc"):
        (src / "modelinfo" / name).write_bytes(Path(__file__).with_name(name).read_bytes())

    def model(file, header, extra, anchor, code):
        path = src / "modelinfo" / file
        text = replace_once(path.read_text("latin-1"), header,
                            header + '\n#include "BetaPress.h"\n' +
                            '\n'.join(f'#include "{name}.inc"' for name in extra))
        path.write_bytes(replace_once(text, anchor, code + '\n' + anchor).encode("latin-1"))

    model("VehicleModelInfo.cpp", '#include "BetaPaint.inc"', ("BetaYakuza", "BetaPlates", "BetaSpace"),
          "\tSetAtomicRenderCallbacks();",
          '    if (!CGeneral::faststricmp(GetModelName(), "yakuza") && BetaPress::Enabled("beta-yakuza-trim"))\n'
          '        BetaYakuza::apply(clump);\n'
          '    if (BetaPress::Enabled("beta-lc-plates")) BetaPlates::apply(clump);\n'
          '    if (!CGeneral::faststricmp(GetModelName(), "blista") && BetaPress::Enabled("beta-space-paint"))\n'
          '        BetaSpace::apply(clump);')
    model("SimpleModelInfo.cpp", '#include "custompipes.h"', ("BetaStands", "BetaMagazine"),
          "\tm_atomics[n] = atomic;",
          '    BetaStands::apply(GetModelName(), atomic, n);\n'
          '    BetaMagazine::apply(GetModelName(), RpAtomicGetGeometry(atomic));')

    path = src / "audio/AudioLogic.cpp"
    text = replace_once(path.read_text("latin-1"), '#include "common.h"',
                        '#include "common.h"\n#include "BetaPress.h"')
    anchor = "\t\t\t\tm_sQueueSample.m_nCounter = 4;\n#ifdef EX_VEHICLE_LOADER"
    text = replace_once(text, anchor,
                        '\t\t\t\tconst auto hornIndex = params.m_nIndex == MI_MANANA - MI_FIRST_VEHICLE &&\n'
                        '\t\t\t\t    BetaPress::Enabled("beta-manana-horn") ? MI_CORPSE - MI_FIRST_VEHICLE : params.m_nIndex;\n'
                        + anchor)
    for field in ("m_nHornSample", "m_nHornFrequency"):
        text = replace_once(text, "aVehicleSettings[params.m_nIndex]." + field,
                            "aVehicleSettings[hornIndex]." + field)
    path.write_bytes(text.encode("latin-1"))
