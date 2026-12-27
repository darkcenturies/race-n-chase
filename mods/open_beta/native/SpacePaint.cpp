#include "ModelServices.h"
#include "Paint.inc"
RNC_EXPORT void Apply(const ModelServices& host,const char* name,RpClump* clump,RwTexture*(*)()) {
    api=&host;
    if(!_stricmp(name,"blista")) BetaSpace::apply(clump);
}
