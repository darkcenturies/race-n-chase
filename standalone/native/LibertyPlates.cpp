#include "ModelServices.h"
static thread_local RwTexture* (*source)();
#include "Plates.inc"
RNC_EXPORT void Apply(const ModelServices& host,const char*,RpClump* clump,RwTexture*(*donor)()) {
    api=&host;
    source=donor;
    BetaPlates::apply(clump);
}
