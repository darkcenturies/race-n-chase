// GTA III stores halo visibility and local light range independently. Only
// fill in missing emitters here. Native timing, damage and fog checks run first.
static void SubmitCollectionLamp(CEntity* entity, const C2dEffect& effect, const CVector& position,
                                 int ordinal)
{
    if (effect.light.size <= 0.f) return;
    const float visibility = effect.light.dist > 0.f ? effect.light.dist : 100.f;
    const float distance = (position - TheCamera.GetPosition()).Magnitude();
    if (distance >= visibility) return;
    const float fade = std::clamp((visibility - distance) / (.2f * visibility), 0.f, 1.f);

    // Keep small decorative bulbs local. Large coronas need not flood a block.
    const float size = std::clamp(effect.light.size, .25f, 4.f);
    float range = 4.f + 2.f * size;
    float power = .45f + .15f * size;
    CVector axis(0.f, 0.f, 0.f);
    const int model = entity->GetModelIndex();
    const char* name = CModelInfo::GetModelInfo(model)->GetModelName();
    if (model == 1258 && !_stricmp(name, "sub_billboard1")) {
        // Three arms sit in front of the print. Aim down and back at the
        // panel, toeing the two outer lamps slightly inward.
        axis = entity->GetRight() * .65f - entity->GetForward() * (effect.pos.y * .045f) - entity->GetUp();
        range = 12.f;
        power = 1.9f;
    } else if ((model == 1259 && !_stricmp(name, "sub_tripbboard")) ||
               (model == 765 && !_stricmp(name, "billboard03"))) {
        // Three-sided advertising towers. Each row serves its own face.
        axis = entity->GetRight() * (-.075f * effect.pos.x) -
               entity->GetForward() * (.075f * effect.pos.y) - entity->GetUp();
        range = 18.f;
        power = 1.35f;
    } else if (model == 1404 && !_stricmp(name, "lamppost2")) {
        // This mast already has an 18 m central light. Retain it and direct
        // the additional amber light straight down from each arm.
        axis = entity->GetUp() * -1.f;
        range = 16.f;
        power = 1.1f;
    }
    const float gain = power * fade / 255.f;
    const float red = effect.col.r * gain, green = effect.col.g * gain, blue = effect.col.b * gain;
    if (axis.MagnitudeSqr() > 0.f)
        Re3PixelLight(CPointLights::LIGHT_DIRECTIONAL, position, axis, range, red, green, blue);
    else
        Re3PixelFixtureLight(entity, ordinal, position, range, red, green, blue);
}
