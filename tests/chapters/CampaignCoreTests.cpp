#include "CampaignRecovery.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

using namespace rnc_campaign;
using Bytes = std::vector<Byte>;

namespace {
void require(bool ok) { if (!ok) std::abort(); }
void word(Bytes& data, unsigned at, unsigned n) {
    for (unsigned i=0; i<4; ++i) data[at+i] = Byte(n >> (8*i));
}
Script view(const Bytes& data) { return {data.data(), unsigned(data.size())}; }
void section(Bytes& data, unsigned pos, unsigned end, Byte tag, Byte type=1) {
    data[pos]=2;
    data[pos+2]=type;
    word(data,pos+3,end);
    data[pos+7]=tag;
}

void streamBindings() {
    Bytes table(148);
    section(table,0,8,'s');
    section(table,8,20,0);
    section(table,20,44,1);
    section(table,44,116,2);
    section(table,116,128,3);
    section(table,128,144,4);
    word(table,52,16);
    word(table,56,2);
    table[60]='X';
    word(table,80,900);
    word(table,84,12);
    table[88]='Y';
    word(table,112,8);
    word(table,136,35);
    Extent files[2] = {{0,1,1,{35}}, {0,2,1,{0}}};
    Stream bound[2]{};
    unsigned maximum=0;
    auto bind = [&] {
        return streams(view(table),files,2,[](const char* name) {
            return *name=='Y' ? 0 : *name=='X' ? 1 : -1;
        },bound,maximum);
    };
    require(view(table).objects('s',4,false));
    require(!view(table).objects('m',4,false));
    require(bind() && maximum==16 && bound[0].index==1 && bound[1].bytes==12);
    for (auto off : {56u,60u,84u,112u,136u}) {
        auto old=table[off];
        table[off]=0;
        require(!bind());
        table[off]=old;
    }
    table[60]='Y';
    require(!bind());
    require(files[1].fits(1,3,files,1));
    files[1].start=1;
    require(!files[1].fits(1,3,files,1));
    files[1].start=3;
    require(!files[1].fits(1,3,files,1));
    Byte dst[4]{};
    require(!payload(dst,4,[](Byte*,unsigned n) { return n; }));
    require(!payload(dst,4,[](Byte* p,unsigned n) { p[0]=1; return n-1; }));
    require(payload(dst,4,[](Byte* p,unsigned n) { p[0]=1; return n; }));
    require(!payload(dst,4,[](Byte* p,unsigned n) { p[0]=1; return n; },files[0].prefix));
}

void saveLayout() {
    Bytes main(60);
    section(main,0,16,0);
    section(main,16,28,0);
    section(main,28,52,0);
    word(main,44,1);
    SaveLayout layout{24,0,136,128,16,6};
    Bytes save(16+16+24+4+136);
    memcpy(save.data(),"SCR",4);
    word(save,4,unsigned(save.size()-8));
    word(save,8,16);
    memcpy(save.data()+12,main.data(),8);
    word(save,28,24);
    word(save,44,60);
    word(save,48,100);
    word(save,52,1);
    word(save,56,1);
    word(save,76,52);
    require(layout.valid(view(save),view(main),100));
    for (auto off : {4u,8u,12u,28u,44u,48u,52u,56u,76u,104u}) {
        save[off]^=255;
        require(!layout.valid(view(save),view(main),100));
        save[off]^=255;
    }
    for (unsigned n=0; n<save.size(); ++n) {
        word(save,4,n-8);
        require(!layout.valid({save.data(),n},view(main),100));
    }
}

void recovery() {
    static StoriesRecovery bindings;
    Bytes main(88);
    section(main,0,48,'m',6);
    section(main,48,64,0,6);
    section(main,64,88,0,6);
    const Bytes guard{0x5b,2,204,3,0x4d,0,6,88,0,0,0,0xfa,1,204,3,204,4};
    const Bytes movement{0x53,0x83,204,6,4,0x80,0x3f,1,1};
    for (int i=0;i<2;++i) {
        main.insert(main.end(),guard.begin(),guard.end());
        main.insert(main.end(),movement.begin(),movement.end());
    }
    const Bytes setup{0x85,1,204,7,0x19,6,204,8,0xa0,2,7,255,1,1,1,204,6,0xcc,1,204,6};
    require(view(main).objects('m',2,true));
    bindings.begin(view(main));
    bindings.overlay(view(setup),2);
    require(bindings.character==4 && bindings.player==3 && bindings.worldOffset(28)==32);
    require(!bindings.worldOffset(32));
    require(bindings.objects[6].ready() && bindings.objects[6].contains(0.5f,0,0));
    require(!bindings.objects[6].contains(1.5f,0,0));
    auto other=setup;
    other[7]=9;
    other[11]=254;
    bindings.overlay(view(other),3);
    require(!bindings.worldOffset(28) && !bindings.objects[6].ready());
    for (unsigned n=0; n<setup.size(); ++n) {
        bindings.begin(view(main));
        bindings.overlay({setup.data(),n},2);
        require(!bindings.objects[6].ready());
    }
    main[88+16]=9; // Two different output slots are insufficient evidence.
    bindings.begin(view(main));
    require(!bindings.character);
    word(main,56,0xffffffff);
    require(!view(main).objects('m',2,true));
}
}

int main() {
    streamBindings();
    saveLayout();
    recovery();
}
