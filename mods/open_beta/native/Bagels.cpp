#include "ModelServices.h"
#include "Cart.inc"
RNC_EXPORT void Apply(const ModelServices& host,const char* name,RpAtomic* atomic,int lod) {
    api=&host;
    BetaStands::apply(name,atomic,lod);
}
