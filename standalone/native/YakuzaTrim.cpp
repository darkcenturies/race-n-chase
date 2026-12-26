#include "ModelServices.h"
#include "Trim.inc"
RNC_EXPORT void Apply(const ModelServices& host,const char* name,RpClump* clump,RwTexture*(*)()) {
    api=&host;
    if(!_stricmp(name,"yakuza")) BetaYakuza::apply(clump);
}
