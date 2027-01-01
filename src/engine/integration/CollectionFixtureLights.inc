#include "ModData.h"
// GTA III stores halo visibility and local light range independently. Only
// fill in missing emitters here. Native timing, damage and fog checks run first.
static void SubmitCollectionLamp(CEntity* entity, const C2dEffect& effect, const CVector& position,
                                 int ordinal)
{
    if (effect.light.size <= 0.f) return;
    struct Beam {
        int model;
        std::string name;
        float x,dx,y,dy,z,range,power;
    };
    struct FixtureSet {
        float visibility,fade,minSize,maxSize,range,rangeSlope,power,powerSlope;
        std::vector<Beam> beams;
    };
    static const auto settings=[] {
        FixtureSet lights{};
        for (const auto& row : ModData::Rows("world")) {
            if (row.size()==9 && row[0]=="lamp") {
                size_t i=1;
                for (auto* part : {&lights.visibility,&lights.fade,&lights.minSize,&lights.maxSize,
                                   &lights.range,&lights.rangeSlope,&lights.power,&lights.powerSlope})
                    if (!ModData::Number(row[i++],*part)) return FixtureSet{};
                if (lights.visibility<=0 || lights.fade<=0 || lights.fade>1 ||
                    lights.minSize<0 || lights.maxSize<lights.minSize) return FixtureSet{};
            }
            if (row.size()==10 && row[0]=="beam") {
                Beam beam{};
                if (!ModData::Integer(row[1],beam.model) || row[2].empty()) continue;
                beam.name=row[2];
                size_t i=3;
                for (auto* part : {&beam.x,&beam.dx,&beam.y,&beam.dy,&beam.z,&beam.range,&beam.power})
                    if (!ModData::Number(row[i++],*part)) return FixtureSet{};
                lights.beams.push_back(beam);
            }
        }
        return lights;
    }();
    if (settings.visibility<=0) return;
    const float visibility=effect.light.dist>0.f ? effect.light.dist : settings.visibility;
    const float distance=(position-TheCamera.GetPosition()).Magnitude();
    if (distance>=visibility) return;
    const float fade=std::clamp((visibility-distance)/(settings.fade*visibility),0.f,1.f);
    const float size=std::clamp(effect.light.size,settings.minSize,settings.maxSize);
    float range=settings.range+settings.rangeSlope*size;
    float power=settings.power+settings.powerSlope*size;
    CVector axis(0.f,0.f,0.f);
    const int model=entity->GetModelIndex();
    const char* name=CModelInfo::GetModelInfo(model)->GetModelName();
    for (const auto& beam : settings.beams) {
        if (model!=beam.model || _stricmp(name,beam.name.c_str())) continue;
        axis=entity->GetRight()*(beam.x+beam.dx*effect.pos.x)+
             entity->GetForward()*(beam.y+beam.dy*effect.pos.y)+entity->GetUp()*beam.z;
        range=beam.range;
        power=beam.power;
        break;
    }
    if (range<=0 || power<=0) return;
    const float gain = power * fade / 255.f;
    const float red = effect.col.r * gain, green = effect.col.g * gain, blue = effect.col.b * gain;
    if (axis.MagnitudeSqr() > 0.f)
        Re3PixelLight(CPointLights::LIGHT_DIRECTIONAL, position, axis, range, red, green, blue);
    else
        Re3PixelFixtureLight(entity, ordinal, position, range, red, green, blue);
}
