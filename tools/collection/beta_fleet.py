"""Install the two Beta vehicle switches and prepare the collection's re3 host."""
import argparse
from pathlib import Path

from tools.collection import e3_weather

MODS = {"beta-dark-glass": "Dark Vehicle Glass", "beta-vehicle-lighting": "Beta Vehicle Lighting"}
LIGHTING = "beta-vehicle-lighting"


def manifest_bytes(key, enabled):
    return (f'<mod schema="1" id="{key}" name="{MODS[key]}" category="Vehicles" '
            f'engines="re3" feature="{key}" defaultEnabled="{str(enabled).lower()}" />\n').encode()


def install(root):
    root = Path(root).resolve()
    selected = list(e3_weather.profiles(root, set()))
    folder = root / "modloader" / e3_weather.EDITION
    if not (folder / "E3 Demo Mission/files/data/main.scm").is_file():
        raise ValueError("Select a collection with the E3 demo installed")
    for key, name in MODS.items():
        manifest = folder / name / "mod.xml"
        xml = manifest_bytes(key, key != LIGHTING)
        if manifest.exists():
            old = manifest.read_bytes()
            if old == xml:
                continue
            if key != LIGHTING or old != manifest_bytes(LIGHTING, True):
                raise ValueError(f"Unexpected manifest at {manifest}")
        else:
            manifest.parent.mkdir()
        manifest.write_bytes(xml)
    # An existing Story profile predates the shared paint default. Do not mount
    # the Demo mission, change the save variant, or reference an absent layer.
    paint = "loose-vehicle-571f18525be589544f1a"
    share_paint = ((folder / "E3 Flat Vehicle Paint/files/esperant.dff").is_file()
                   and paint in selected[0].read_text("utf-8-sig").splitlines())
    # Leave explicit lighting opt-ins intact when refreshing the fleet.
    defaults = [key for key in MODS if key != LIGHTING]
    if share_paint:
        defaults.append(paint)
    for profile in selected:
        e3_weather.enable(profile, defaults)


def patch(engine):
    def edit(path, old, new):
        target = engine / "src" / path
        raw = target.read_bytes()
        if b"\r\n" in raw:
            old, new = (s.replace("\n", "\r\n") for s in (old, new))
        if raw.count(old.encode()) != 1:
            raise ValueError(f"Expected one {old} in {target}")
        target.write_bytes(raw.replace(old.encode(), new.encode()))

    src = Path(__file__).with_name("CollectionBetaFleet.inc")
    (engine / "src/modelinfo" / src.name).write_bytes(src.read_bytes())
    edit("modelinfo/VehicleModelInfo.cpp", '#include "ModelInfo.h"',
         '#include "ModelInfo.h"\n#include "CollectionFeatures.h"\n#include "CollectionBetaFleet.inc"')
    edit("modelinfo/VehicleModelInfo.cpp", "Gta2kVehicleMaterials(this);",
         "Gta2kVehicleMaterials(this);\n\tApplyBetaFinish(this);")
    from tools.collection.beta_fire_monitor import patch as patch_fire_monitor
    patch_fire_monitor(engine)
    # Use the normal follow camera. Never pin the orientation in the update loop.
    behind = "TheCamera.SetCameraDirectlyBehindForFollowPed_CamOnAString();"
    edit("control/Script4.cpp", behind, behind + """
        if (CollectionFeatures::IiiBeta()) {
            extern float fAngleDist, fTranslateCamUp, fDefaultAlphaOrient;
            fAngleDist = 2.86f;
            fTranslateCamUp = 0.50f;
            fDefaultAlphaOrient = DEGTORAD(1.3f);
            TheCamera.m_fPedZoomValueSmooth = 1.7f;
            TheCamera.Cams[TheCamera.ActiveCam].Alpha = fDefaultAlphaOrient;
        }""")
    edit("core/Radar.cpp", "m_radarRange = 350.0f;", """m_radarRange = 350.0f;
    if (CollectionFeatures::IiiBeta()) {
        m_radarRange = RADAR_MIN_RANGE;
        RadarZoomOutTimer = -2000; // No pending zoom-out at game time zero.
    }""")

    # Reuse the native suspension lines and the player-owned collision copy.
    # Run before choosing the collision model, including the first frame after exit.
    auto = "vehicles/Automobile.cpp"
    edit(auto, "float brake = 0.0f;\n\n\tif(bUsingSpecialColModel)", """float brake = 0.0f;

    if (GetModelIndex() == MI_ESPERANT &&
        (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) &&
        (GetStatus() == STATUS_PLAYER || bUsingSpecialColModel))
        HydraulicControl();

    if(bUsingSpecialColModel)""")
    edit(auto, """if(playerInfo->m_pVehicleEx && playerInfo->m_pVehicleEx == this)
\t\t\tplayerInfo->m_pVehicleEx->bUsingSpecialColModel = false;
\t\tplayerInfo->m_pVehicleEx = this;""", """if (playerInfo->m_pVehicleEx && playerInfo->m_pVehicleEx != this) {
            auto *previous = static_cast<CAutomobile *>(playerInfo->m_pVehicleEx);
            previous->bUsingSpecialColModel = false;
            previous->m_hydraulicState = 0;
            previous->SetupSuspensionLines();
        }
        playerInfo->m_pVehicleEx = this;
        RegisterReference((CEntity **)&playerInfo->m_pVehicleEx);""")
    # Avoid a second sound at acquisition, and accept a horn tap on the entry frame.
    edit(auto, """normalSpringLength = normalUpperLimit - (normalLowerLimit+HYDRAULIC_LOWER_EXT);
\t\t\tDMAudio.PlayOneShot(m_audioEntityId, SOUND_CAR_HYDRAULIC_2, 0.0f);""",
         "normalSpringLength = normalUpperLimit - (normalLowerLimit+HYDRAULIC_LOWER_EXT);")
    edit(auto, "specialColModel->boundingSphere.radius = radius;\n\t\treturn;",
         """specialColModel->boundingSphere.radius = radius;
        if (!CPad::GetPad(0)->HornJustDown())
            return;""")

    # Keep both rear lines at their stock geometry, including the low stance,
    # horn impulse and analog adjustments. Exit still restores all four lines.
    cpp = (engine / "src" / auto).read_bytes().decode("latin1").replace("\r\n", "\n")
    start = cpp.index("// Player car", cpp.index("CAutomobile::HydraulicControl(void)"))
    end = cpp.index("if(setPrevRatio)", start)
    suspension = cpp[start:end]
    loop = "for(i = 0; i < 4; i++)"
    if suspension.count(loop) != 7:
        raise ValueError("Unexpected player hydraulic loops")
    wheels = """const bool frontLift = GetModelIndex() == MI_ESPERANT &&
        (CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory());
    auto nextWheel = [frontLift](int wheel) {
        if (!frontLift) return wheel + 1;
        return wheel == CARWHEEL_FRONT_LEFT ? int(CARWHEEL_FRONT_RIGHT) : 4;
    };
    """
    edit(auto, suspension, wheels + suspension.replace(
        loop, "for(i = frontLift ? CARWHEEL_FRONT_LEFT : 0; i < 4; i = nextWheel(i))"))

    # The road projection and the light received by the emitter are independent.
    # Leave the registered world light alone so nearby objects keep their colors.
    edit("vehicles/Automobile.cpp", "&pos, c, s, s, -c, r, g, b, 8.0f);",
         "&pos, c, s, s, -c, r * roadScale, g * roadScale, b * roadScale, 8.0f);")
    road = "CShadows::StoreCarLightShadow(this, (uintptr)this + 21, gpShadowHeadLightsTex,"
    edit("vehicles/Automobile.cpp", road,
         "const int roadScale = CollectionFeatures::BetaVehicleLighting() ? 2 : 1;\n\t\t\t" + road)
    edit("vehicles/Vehicle.cpp", '#include "RadioHost.h"', '#include "RadioHost.h"\n#include "CollectionFeatures.h"')
    edit("vehicles/Vehicle.cpp", "float lighting = CPointLights::GenerateLightsAffectingObject(&coors);",
         """const bool flashing = m_bSirenOrAlarm && CollectionFeatures::BetaVehicleLighting() &&
            (GetModelIndex() == MI_POLICE || GetModelIndex() == MI_ENFORCER);
        const CVector beacon = flashing ? coors + GetUp()*2.0f : coors;
        float lighting = CPointLights::GenerateLightsAffectingObject(&coors, flashing ? &beacon : nil);""")
    signature = "GenerateLightsAffectingObject(Const CVector *objCoors"
    edit("renderer/PointLights.h", signature + ")", signature + ", const CVector *beacon = nil)")
    edit("renderer/PointLights.cpp", signature + ")", signature + ", const CVector *beacon)")
    edit("renderer/PointLights.cpp", "ret = 1.0f;", """ret = 1.0f;
    int emitter = -1;
    float fill = 1.0f;
    if (beacon) {
        // Match the roof lamp submitted by Automobile. Its peak is (255/6)*0.02.
        for (int j = 0; j < NumLights; ++j) {
            const CRegisteredPointLight &lamp = aLights[j];
            if (lamp.type == LIGHT_POINT && lamp.radius == 12.0f && (lamp.coors - *beacon).Magnitude() < 0.15f) {
                emitter = j;
                fill -= Min(Max(lamp.blue, lamp.red * 0.52f) / 0.84f, 1.0f);
                break;
            }
        }
    }""")
    edit("renderer/PointLights.cpp",
         "if(intensity > 0.0f)\n\t\t\t\t\t\t\tAddAnExtraDirectionalLight(Scene.world,",
         """if (intensity > 0.0f) {
                            float r = aLights[i].red, g = aLights[i].green, b = aLights[i].blue;
                            if (i == emitter) {
                                r = 1.5f * r + 0.26f * b;
                                b *= 1.5f;
                            } else {
                                intensity *= fill;
                            }
                            AddAnExtraDirectionalLight(Scene.world,""")
    edit("renderer/PointLights.cpp",
         "aLights[i].red*intensity, aLights[i].green*intensity, aLights[i].blue*intensity);",
         "r*intensity, g*intensity, b*intensity);\n\t\t\t\t\t\t}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection", type=Path)
    install(parser.parse_args().collection)
