#include "ModelServices.h"
#include "Magazine.inc"
RNC_EXPORT void Apply(const ModelServices& host,const char* name,RpAtomic* atomic,int) {
    api=&host;
    BetaMagazine::apply(name,host.geometry(atomic));
}
