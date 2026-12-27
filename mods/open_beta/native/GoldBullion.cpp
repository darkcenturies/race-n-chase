#include "ModelServices.h"
RNC_EXPORT void Apply(const ModelServices& host,const char* name,RpAtomic* atomic,int) {
    auto* g = host.geometry(atomic);
    if (!g || g->instData || (g->flags & rw::Geometry::NATIVE) ||
        g->numVertices != 312 || g->numTriangles != 264 || g->matList.numMaterials != 1 ||
        _stricmp(name,"bullion")) return;
    auto* bar = g->matList.materials[0];
    if (!bar || !bar->texture || _stricmp(bar->texture->name,"yellow64") || !g->colors) return;
    for(int i=0;i<g->numVertices;++i) {
        auto& c=g->colors[i];
        c.green=c.green*77/100;
        c.blue=c.blue*21/100;
    }
    if(host.effects(bar)==rpMATFXEFFECTENVMAP) host.reflection(bar,.28f);
}
