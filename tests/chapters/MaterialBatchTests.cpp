#include "MaterialBatch.h"
#include <cstdlib>

int main() {
    for(unsigned mask=0;mask<8;++mask) {
        RncMaterialBatch<unsigned> b;
        for(unsigned n=0;n<3;++n) if (mask & (1u<<n)) {
            b.change(n,999);
            b.change(n,n+100);
        }
        unsigned visited=0,calls=0;
        b.flush([&](unsigned first,unsigned count,const unsigned* sets) {
            if (!count || first+count>3) std::abort();
            ++calls;
            for(unsigned k=0;k<count;++k) {
                if (sets[k]!=first+k+100 || (visited & (1u<<(first+k)))) std::abort();
                visited |= 1u<<(first+k);
            }
        });
        if (visited!=mask || calls!=(mask==5?2u:mask?1u:0u)) std::abort();
    }
}
