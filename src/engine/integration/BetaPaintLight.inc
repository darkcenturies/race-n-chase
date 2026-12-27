// Limit the change to one vehicle, including its deferred glass. Occupants
// have already drawn and the original lights must be back before RemoveLighting.
namespace {
class BetaPaintLight {
    RwRGBAReal previous;
    bool active = false;
    bool stretch = false;
    bool light, tint;
public:
    void Begin(CVehicle *vehicle)
    {
        if (!CollectionFeatures::BetaPackPaint() || vehicle->bRenderScorched)
            return;
        active = true;
        stretch = vehicle->GetModelIndex() == MI_STRETCH;
        previous = pAmbient->color;
        float scale = stretch ? .65f : .50f;
        pAmbient->setColor(previous.red * scale, previous.green * scale, previous.blue * scale);
        if (stretch) {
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
        if (stretch) {
            rw::MatFX::envMapApplyLight = light;
            rw::MatFX::envMapUseMatColor = tint;
        }
    }
};
}
