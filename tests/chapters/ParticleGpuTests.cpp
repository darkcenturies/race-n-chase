#include "ParticleGpu.h"
#include <cstdlib>
#include <cstdio>

#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"failed at %d: %s\n",__LINE__,#x); std::abort(); } } while(0)

using namespace rnc::particle;

template<unsigned Stride, bool World>
void verify() {
    Replay<2> replay{};
    unsigned char mapped[replay.capacity+1]{};
    unsigned char source[Stride*12+1]{};
    auto data=source+1; // exercise unaligned reads as in a packed stream
    constexpr Layout layout=World ? Layout::World : Layout::Screen;
    constexpr unsigned indices[]={0,1,2,World?1u:3u,0,World?3u:2u};
    for(unsigned i=0;i<12;++i) {
        for(unsigned j=0;j<Stride;++j)
            data[i*Stride+j]=static_cast<unsigned char>(i/6*4+indices[i%6]+j);
        if(World) std::memset(data+i*Stride+12,int(i),12);
    }

    Packet packet{};
    CHECK(!replay.stage(mapped,nullptr,6,layout,packet));
    CHECK(!replay.stage(nullptr,data,6,layout,packet));
    CHECK(!replay.stage(mapped,data,0,layout,packet));
    CHECK(!replay.stage(mapped,data,7,layout,packet));
    CHECK(!replay.stage(mapped,data,18,layout,packet));
    CHECK(!replay.stage(mapped,data,UINT32_MAX,layout,packet));
    data[11*Stride-1]^=1; // seam in the second quad requires the entire batch to fall back
    CHECK(!replay.stage(mapped,data,12,layout,packet));
    data[11*Stride-1]^=1;
    CHECK(replay.stage(mapped,data,12,layout,packet));
    CHECK(packet.vertices==0 && packet.changed==2);
    CHECK(!replay.stage(mapped,data,6,layout,packet));

    Command cmd{};
    std::memcpy(&cmd,mapped+packet.arguments,sizeof(cmd));
    CHECK(cmd.count==12 && cmd.instances==1 && !cmd.first && !cmd.vertexOffset && !cmd.firstInstance);
    CHECK(!(packet.arguments%4) && !(packet.indices%2));
    for(unsigned i=0;i<12;++i) {
        uint16_t index;
        std::memcpy(&index,mapped+packet.indices+2*i,2);
        CHECK(index==i/6*4+indices[i%6]);
        for(unsigned j=0;j<Stride;++j) {
            const unsigned char expected=World && j>=12 && j<24 ? 0 : data[i*Stride+j];
            CHECK(mapped[index*Stride+j]==expected);
        }
    }

    replay.begin();
    CHECK(replay.stage(mapped,data,12,layout,packet) && !packet.changed);
    replay.begin();
    data[8*Stride]^=1; // unique world corner, repeated screen corner
    if(!World) data[11*Stride]^=1;
    CHECK(replay.stage(mapped,data,12,layout,packet) && packet.changed==1);
    replay.begin();
    CHECK(replay.stage(mapped,data,6,layout,packet) && !packet.changed && !packet.vertices);
    const auto command=packet.arguments;
    CHECK(replay.stage(mapped,data+6*Stride,6,layout,packet));
    CHECK(!packet.changed && packet.vertices==4*Stride && packet.arguments==command);
    replay.reset();
    std::memset(mapped,0,sizeof(mapped));
    CHECK(replay.stage(mapped,data,12,layout,packet) && packet.changed==2);
    std::memcpy(&cmd,mapped+packet.arguments,sizeof(cmd));
    CHECK(cmd.count==12 && mapped[replay.capacity]==0);
}

int main() {
    verify<28,false>();
    verify<36,true>();
    std::puts("Billboard index reconstruction, slot replay, fallback and reuse passed");
}
