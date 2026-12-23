"""Add the native searchlight lens response to the close automobile lamps."""

from pathlib import Path

from tools.collection.prepare_re3 import replace_once


def patch(engine_root):
    renderer = engine_root / "src/renderer"
    unit = renderer / "Coronas.cpp"
    code = unit.read_text(encoding="latin-1")
    anchor = "void\nCCoronas::Render(void)\n{"
    # beta_live subsequently maps this condition onto the linked session, as
    # for Cinema Evening. Read the current component once per render.
    code = replace_once(code, anchor, """#include "BetaHeadlightFlares.h"

bool BetaHeadlightFlaresEnabled()
{
    return (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
        CollectionFeatures::Component("beta-headlight-flares", false);
}

""" + anchor + """
    const bool carFlares = BetaHeadlightFlaresEnabled();""")
    # Keep the +6/+7 headlight sprites, lamp IDs, tracked fades, and reflected
    # light untouched. Only the additional screen-space images are affected.
    code = replace_once(code,
        "if(aCoronas[i].flareType != FLARE_NONE && Gta2kCoronaFlareVisible(aCoronas[i])){",
        """const auto &lamp = aCoronas[i];
                auto flareType = lamp.flareType;
                int flareFade = totalFade;
                const bool direct = carFlares && flareType == FLARE_NONE &&
                    lamp.texture && lamp.texture == gpCoronaTexture[TYPE_HEADLIGHT] &&
                    fixtureModel[i] == 0;
                if(direct && !lamp.offScreen){
                    const auto &eye = TheCamera.GetPosition();
                    const auto delta = eye - lamp.coors;
                    const float distance = delta.Magnitude();
                    flareFade = BetaHeadlightFade(totalFade, lamp.someAngle, distance,
                        spriteCoors.x / screenw, spriteCoors.y / screenh);
                    // The native streak test may be two seconds old. Check the
                    // bulb now, just beyond the car's own front collision shell.
                    if(flareFade && CWorld::GetIsLineOfSightClear(
                            lamp.coors + delta * (0.25f / distance), eye,
                            true, true, false, true, false, true, false))
                        flareType = FLARE_HEADLIGHTS;
                }
                if(flareType != FLARE_NONE && (direct || Gta2kCoronaFlareVisible(lamp))){""")
    code = replace_once(code, "switch(aCoronas[i].flareType){", "switch(flareType){")
    code = replace_once(code, "(totalFade * flare->alpha)>>8", "(flareFade * flare->alpha)>>8")
    (renderer / "BetaHeadlightFlares.h").write_bytes(
        Path(__file__).with_name("BetaHeadlightFlares.h").read_bytes()
    )
    unit.write_bytes(code.encode("latin-1"))
