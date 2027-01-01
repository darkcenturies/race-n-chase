#include "VehicleRules.h"
// Limit the change to one vehicle, including its deferred glass. Occupants
// have already drawn and the original lights must be back before RemoveLighting.
namespace {
class BetaPaintLight {
    RwRGBAReal previous;
    bool active = false;
    bool reflected = false;
    bool light, tint;
public:
    void Begin(CVehicle *vehicle)
    {
        if (!VehicleRules::PaintEnabled() || vehicle->bRenderScorched)
            return;
        active = true;
        reflected = VehicleRules::Reflection(CModelInfo::GetModelInfo(vehicle->GetModelIndex())->GetModelName());
        previous = pAmbient->color;
        float scale = reflected ? VehicleRules::Paint().light : VehicleRules::Paint().ambient;
        pAmbient->setColor(previous.red * scale, previous.green * scale, previous.blue * scale);
        if (reflected) {
            light = rw::MatFX::envMapApplyLight;
            tint = rw::MatFX::envMapUseMatColor;
            rw::MatFX::envMapApplyLight = rw::MatFX::envMapUseMatColor = false;
        }
    }

    ~BetaPaintLight()
    {
        if (!active)
            return;
        RpLightSetColor(pAmbient, &previous);
        if (reflected) {
            rw::MatFX::envMapApplyLight = light;
            rw::MatFX::envMapUseMatColor = tint;
        }
    }
};
}
