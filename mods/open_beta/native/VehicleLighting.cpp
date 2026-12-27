#include "ModelServices.h"
#include <algorithm>

static CVector ShellCross(const CVector& a,const CVector& b)
{
    return CVector(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);
}
#include "ShellNormals.inc"
#include "VehicleLivery.inc"

RNC_EXPORT void Apply(const ModelServices& host,RpAtomic* atomic,const char* model,bool car)
{
    api=&host;
    auto* geo=host.geometry(atomic);
    for(int i=0;i<geo->matList.numMaterials;++i){
        auto* mat=geo->matList.materials[i];
        auto& surface=mat->surfaceProps;
        const auto& colour=mat->color;
        surface.ambient=mat->texture && BetaLivery(mat->texture->name) ? 1.f : .4f;
        surface.diffuse=1.f;
        if(surface.specular>0.f)surface.specular=.30f;
        if(!_stricmp(model,"esperant") && colour.red==60 && colour.green==255 &&
           !colour.blue && colour.alpha==255)surface.specular=.64f;
    }
    if(car && _stricmp(model,"dodo"))WeightCarShell(atomic);
}

RNC_EXPORT int RoadScale() { return 2; }
RNC_EXPORT float Beacon(bool siren,bool police) { return siren && police ? 2.f : 0.f; }
RNC_EXPORT void Plane(const CVector& up,const CVector& right,const CVector& pos,
                      const CVector& size,float low,const RwRGBA& paint,float* plane)
{
    const float scale=1.f / Max(1.f,size.z/1.65f);
    const float gold=Max(0.f,Min(1.f,(Min(paint.red,paint.green)-paint.blue-45.f)/110.f));
    const auto lateral=right*(2.f/Max(.1f,size.x));
    const float values[]={up.x,up.y,up.z,-DotProduct(up,pos)-low,gold,scale,0.f,0.f,
                          lateral.x,lateral.y,lateral.z,-DotProduct(lateral,pos)};
    std::copy(std::begin(values),std::end(values),plane);
}

#include "PointLights.h"
using DWORD = unsigned long;
#include "VehicleShaders.inc"

RNC_EXPORT const void* Shader(bool env) { return env ? carEnvCode : carCode; }

RNC_EXPORT bool Body(const char* name)
{
    return _strnicmp(name,"wheel",5) && _strnicmp(name,"tyre",4) &&
           _strnicmp(name,"tire",4) && _strnicmp(name,"rim",3) &&
           _strnicmp(name,"glass",5) && _strnicmp(name,"light",5);
}

RNC_EXPORT int Emitter(const CRegisteredPointLight* lamps,int count,const CVector& beacon,float& fill)
{
    for(int j=0;j<count;++j) {
        const auto& lamp=lamps[j];
        if(lamp.type==CPointLights::LIGHT_POINT && lamp.radius==12.f &&
           (lamp.coors-beacon).Magnitude()<.15f) {
            fill-=Min(Max(lamp.blue,lamp.red*.52f)/.84f,1.f);
            return j;
        }
    }
    return -1;
}
RNC_EXPORT void Adjust(bool emitter,float fill,float& red,float& blue,float& intensity)
{
    if(emitter){
        red=1.5f*red+.26f*blue;
        blue*=1.5f;
    }else intensity*=fill;
}
