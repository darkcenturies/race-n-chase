"""Opt-in Beta use of the GTA 2000 night profile in Collection hosts."""

from tools.collection.prepare_re3 import replace_once


def patch(engine_root):
    path = engine_root / "src/extras/EnvironmentHost.cpp"
    code = path.read_text(encoding="latin1")
    code = replace_once(
        code,
        '#include "RoadReflections.h"',
        '#include "RoadReflections.h"\n#include "CollectionFeatures.h"',
    )
    code = replace_once(
        code,
        "    else {frame.rain=frame.wetness=CWeather::WetRoads;",
        """    else {
        static const bool betaRoads = (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
            (CollectionFeatures::Component("beta-night-roads", false) ||
             CollectionFeatures::Component("beta-cinema-evening", false));
        if (betaRoads) {
            gta2k::RoadReflections beta;
            beta.width = 1.65f;
            beta.length = 1.6f;
            beta.brightness = 1.35f;
            return gta2k::RoadReflectionProfile(beta, CClock::GetHours()+CClock::GetMinutes()/60.f, CWeather::WetRoads);
        }
        frame.rain=frame.wetness=CWeather::WetRoads;""",
    )
    code = replace_once(
        code,
        "    const auto* api=Service();if(!api)return value.rain;",
        """    const auto* api=Service();
    if (!api) {
        if (value.extra <= 0.f) return value.rain;
        const auto facts = Facts(corona);
        gta2k::RoadReflectionPoint receiver{};
        bool clear = gta2k::RoadReflectionReceiver(
            {facts.eye.x, facts.eye.y, facts.eye.z}, {facts.light.x, facts.light.y, facts.light.z},
            facts.height, receiver);
        if (clear) {
            const Re3EnvironmentPoint point{receiver.x, receiver.y, receiver.z};
            const auto flags = RE3_SIGHT_BUILDINGS | RE3_SIGHT_OBJECTS | RE3_SIGHT_SEE_THROUGH;
            clear = Sight(nullptr, &facts.eye, &point, flags) != 0;
            // A raised curb can put the receiver just below the pavement.
            // Retry only across a curb-sized rise, keeping the obstruction test.
            if (!clear) {
                bool found = false;
                const float ground = CWorld::FindGroundZFor3DCoord(point.x, point.y, point.z + .25f, &found);
                if (found && ground >= point.z && ground <= point.z + .20f) {
                    const Re3EnvironmentPoint surface{point.x, point.y, ground + .05f};
                    clear = Sight(nullptr, &facts.eye, &surface, flags) != 0;
                }
            }
        }
        return gta2k::RoadReflectionIntensity(value, facts.fade_alpha, clear);
    }""",
    )
    path.write_bytes(code.encode("latin1"))
    patch_lamp_range(engine_root)


def patch_lamp_range(engine_root):
    path = engine_root / "src/renderer/Coronas.cpp"
    code = path.read_text(encoding="latin1")
    code = replace_once(
        code,
        "static BetaGlow\nGetBetaGlow(",
        """static bool CinemaEvening()
{
    static const bool enabled = (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
        CollectionFeatures::Component("beta-cinema-evening", false);
    return enabled;
}

static BetaGlow
GetBetaGlow(""",
    )
    # Draw the native star once on the cinema fixture. Leave its 2DFX
    # colour and all other fixtures and car lights alone.
    code = replace_once(
        code,
        "case 1394: return {2.85f, 1.32f, true};",
        "case 1394: return {2.85f, CinemaEvening() ? 0.f : 1.32f, true};",
    )
    # The stock eighth-power falloff contracts the horizontal headlight
    # streak almost entirely when viewed from across the lane. Keep its
    # peak and edge width, broadening only the front-facing arc.
    code = replace_once(
        code,
        "float wscale = 6.0f*sq(sq(sq(f))) + 0.5f;",
        """float wscale = 6.0f*sq(sq(sq(f))) + 0.5f;
                        if (CinemaEvening() && aCoronas[i].someAngle > HALFPI) {
                            const float facing = -Cos(aCoronas[i].someAngle);
                            wscale = .5f + 6.f * sq(facing);
                        }""",
    )
    code = replace_once(
        code,
        "const auto road=Gta2kRoadReflectionsFrame();",
        """const auto road=Gta2kRoadReflectionsFrame();
    static const bool betaLamps = CinemaEvening() ||
        ((CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
         CollectionFeatures::Component("beta-night-roads", false));
    const float nightGain = CinemaEvening() ?
        gta2k::NightWeight(CClock::GetHours() + CClock::GetMinutes() / 60.f) : 0.f;""",
    )
    code = replace_once(
        code,
        "drawDist = Min(drawDist, 55.0f);",
        """// Match the lamp's own range. Projection still reduces the footprint.
                    const int model = fixtureModel[i];
                    const bool streetLamp = betaLamps &&
                        (model == 1394 || model == 1393 || model == 1345 || model == 1404);
                    drawDist = streetLamp ? aCoronas[i].drawDist : Min(drawDist, 55.0f);
                    // Check the light's path across the block. Thin props such as the
                    // foreground pole should not suppress the whole pavement highlight.
                    if (streetLamp) {
                        const auto& lamp = aCoronas[i];
                        const auto& eye = TheCamera.GetPosition();
                        const auto& pos = lamp.coors;
                        gta2k::RoadReflectionPoint receiver{};
                        if (!gta2k::RoadReflectionReceiver({eye.x, eye.y, eye.z},
                                {pos.x, pos.y, pos.z}, lamp.heightAboveRoad, receiver)) continue;
                        const CVector surface(receiver.x, receiver.y, receiver.z + .16f); // raised curb
                        if (!CWorld::GetIsLineOfSightClear(pos, surface,
                                true, false, false, false, false, true)) continue;
                    }""",
    )
    code = replace_once(
        code,
        "distanceFade = Clamp(distanceFade, 0.0f, 1.0f);",
        "distanceFade = streetLamp ? 1.0f : Clamp(distanceFade, 0.0f, 1.0f);",
    )
    # Wetness from rain can suppress the profile's extra component. Apply
    # the evening multiplier to the actual visible highlight in both cases.
    # Split the additive draw so no 8-bit colour channel wraps around.
    start = code.index("CSprite::RenderBufferedOneXLUSprite(", code.index("if(intensity<=0)continue;"))
    draw = code[start : code.index(");", start) + 2]
    scaled = replace_once(draw, "road.width,", "road.width * (1.f + nightGain),")
    scaled = replace_once(scaled, "road.length,", "road.length * (1.f + .18f * nightGain),")
    code = replace_once(
        code,
        draw,
        """auto reflect = [&](int strength) {
                            """ + scaled.replace("intensity *", "strength *") + """
                        };
                        reflect(intensity);
                        const int extra = int(intensity * nightGain);
                        if (extra > 0) reflect(extra);""",
    )
    path.write_bytes(code.encode("latin1"))
