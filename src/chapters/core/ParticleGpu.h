#pragma once
#include <cstdint>
#include <cstring>

// The two immediate sprite formats both send six vertices per billboard.
// Keep the original winding and provoking vertex. Only collapse a duplicated
// corner when every input the shader can read is identical.
namespace rnc { namespace particle {
enum class Layout { Screen, World };
struct Packet {
    unsigned vertices, indices, arguments, changed;
};
struct Command {
    uint32_t count, instances, first;
    int32_t vertexOffset;
    uint32_t firstInstance;
};

template<unsigned Quads=2048>
class Replay {
    static_assert(Quads && Quads<=16384, "16-bit billboard indices");
    static constexpr unsigned bytes=Quads*4*36;
    static constexpr unsigned indexBytes=Quads*6*2;
    static constexpr unsigned commands=bytes+2*indexBytes;
    unsigned char shadow[bytes];
    unsigned used=0, valid=0;
    bool initialized=false;

    // Immutable for this allocation. Binding an index base selects the
    // corner pattern. The draw size alone selects the indirect command.
    void prepare(unsigned char* mapped) {
        for(unsigned i=0;i<Quads;++i) {
            const uint16_t a=uint16_t(4*i),b=uint16_t(a+1),c=uint16_t(a+2),d=uint16_t(a+3);
            const uint16_t screen[]={a,b,c,d,a,c}, world[]={a,b,c,b,a,d};
            std::memcpy(mapped+bytes+12*i,screen,12);
            std::memcpy(mapped+bytes+indexBytes+12*i,world,12);
            const Command cmd{6*(i+1),1,0,0,0};
            std::memcpy(mapped+commands+i*sizeof(Command),&cmd,sizeof(cmd));
        }
        initialized=true;
    }
    template<bool World>
    static bool equal(const unsigned char* a,const unsigned char* b) {
        // The unlit world layout has a hole for normals, which immediate
        // emitters need not initialize. Never read or compare those bytes.
        return World ? !std::memcmp(a,b,12) && !std::memcmp(a+24,b+24,12)
                     : !std::memcmp(a,b,28);
    }
    template<bool World>
    bool record(unsigned char* mapped,const unsigned char* input,unsigned n,Packet& out) {
        constexpr unsigned size=World ? 36 : 28;
        if(!mapped || !input || !n || n%6 || n/6>(bytes-used)/(4*size) || n/6>Quads)
            return false;
        const unsigned quads=n/6;
        for(unsigned i=0;i<quads;++i) {
            const auto v=input+i*6*size;
            if(!equal<World>(v,v+4*size) ||
               !equal<World>(v+(World?1:2)*size,v+(World?3:5)*size)) return false;
        }
        if(!initialized) prepare(mapped);
        out={used,bytes+(World?indexBytes:0),commands+(quads-1)*unsigned(sizeof(Command)),0};
        for(unsigned i=0;i<quads;++i) {
            const auto v=input+i*6*size;
            unsigned char packed[size*4];
            if(World) {
                for(unsigned j=0;j<4;++j) {
                    const auto src=v+(j==3 ? 5 : j)*size;
                    std::memcpy(packed+j*size,src,12);
                    std::memset(packed+j*size+12,0,12);
                    std::memcpy(packed+j*size+24,src+24,12);
                }
            } else std::memcpy(packed,v,4*size);
            if(used+4*size>valid || std::memcmp(shadow+used,packed,4*size)) {
                std::memcpy(shadow+used,packed,4*size);
                std::memcpy(mapped+used,packed,4*size);
                ++out.changed;
            }
            used+=4*size;
        }
        if(used>valid) valid=used;
        return true;
    }
public:
    static constexpr unsigned capacity=commands+Quads*unsigned(sizeof(Command));
    // Called after the corresponding frame fence. No earlier command in
    // this frame may have its vertex bytes overwritten.
    void begin() { used=0; }
    void reset() { initialized=false; used=valid=0; }
    bool stage(unsigned char* mapped,const void* vertices,unsigned count,Layout layout,Packet& out) {
        const auto src=static_cast<const unsigned char*>(vertices);
        return layout==Layout::World ? record<true>(mapped,src,count,out)
                                    : record<false>(mapped,src,count,out);
    }
};
}}
