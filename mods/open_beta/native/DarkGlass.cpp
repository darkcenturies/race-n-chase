#include "ModelServices.h"
#include <algorithm>
#include <array>
#include <set>
#include "GlassOrder.inc"

RNC_EXPORT void Apply(const ModelServices& host, RpAtomic* atomic, const char* model, void (*setup)(rw::MeshHeader*))
{
    auto* geo=host.geometry(atomic);
    const bool esperanto=!_stricmp(model,"esperant");
    const char* stripName=!_stricmp(model,"taxi") ? "rdtaxi00" :
        (!_stricmp(model,"police") || !_stricmp(model,"enforcer")) ? "allcolor" : nullptr;
    for(int i=0;i<geo->matList.numMaterials;++i) {
        auto* mat=geo->matList.materials[i];
        const auto& c=mat->color;
        if(!c.alpha || c.alpha>140)continue;
        const auto* name=mat->texture?mat->texture->name:"";
        const bool strip=stripName && !_stricmp(name,stripName);
        if(!strip && !(!mat->texture && c.red==c.green && c.green==c.blue) &&
           _stricmp(name,"allcolor") && _stricmp(name,"rdriviera00") &&
           _stricmp(name,"rdambulan00") && _stricmp(name,"rdpickup00") &&
           _stricmp(name,"rdreliant00") && _stricmp(name,"rdnova00"))continue;
        if(strip)host.assign(mat,nullptr);
        const RwRGBA smoked={8,14,20,150}, tinted={18,30,40,84};
        host.colour(mat,esperanto?&smoked:&tinted);
        if(esperanto)mat->surfaceProps.specular=.10f;
    }
    BetaGlassLast(geo,true,esperanto,setup);
}
