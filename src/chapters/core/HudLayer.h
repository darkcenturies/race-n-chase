#pragma once
#include "HudCache.h"

// The retained layer stores a sequence of screen draws in submission order.
// A command is allowed to grow only while its frame is being recorded and
// the caller certifies that the live graphics state has not changed.
namespace rnc { namespace hud {
enum class Primitive : unsigned { List, Strip, Fan };
struct Packet { unsigned first, count; };
struct Command {
    uint32_t count, instances, first;
    int32_t vertexOffset;
    uint32_t firstInstance;
};
struct Emit { bool issue; unsigned offset; };

template<unsigned Vertices=8192,unsigned Indices=16384,unsigned Draws=512>
class Layer {
    static_assert(Vertices && Vertices<=65535 && Indices && !(Indices%2) && Draws, "HUD capacity");
    static constexpr unsigned stride=28;
    struct Record {
        unsigned vertex,vertices,first,inputs;
        bool indexed;
        Primitive primitive;
        Format format;
    };
    Record history[Draws];
    unsigned char source[Vertices*stride];
    unsigned char sourceIndices[Indices*2];
    unsigned prior=0, items=0, vertices=0, indices=0, commands=0;
    Command last{};
    bool open=false;

    static unsigned read(const unsigned char* input,unsigned i) {
        if(!input) return i;
        uint16_t index;
        std::memcpy(&index,input+2*i,2);
        return index;
    }

public:
    static constexpr unsigned indexBase=Vertices*stride;
    static constexpr unsigned commandBase=indexBase+Indices*2;
    static constexpr unsigned capacity=commandBase+Draws*sizeof(Command);

    void reset() { items=prior=0; begin(); }
    void begin() {
        prior=items;
        items=vertices=indices=commands=0;
        open=false;
    }
    void barrier() { open=false; }
    bool joinable() const { return open; }

    // Returns a range in the retained triangle-list buffer. Geometry from a
    // prior slot visit is reused only after matching shape and exact bytes.
    template<class Convert>
    bool stage(unsigned char* mapped, const Bytes& data, Primitive primitive,
               Packet& range, Convert convert) {
        if(!mapped || items>=Draws || !data.valid(commandBase) ||
           data.size%stride || data.size/stride>Vertices-vertices ||
           data.indexSize/2>Indices-indices) return false;
        const unsigned n=unsigned(data.size/stride);
        const unsigned inputs=data.indexSize ? unsigned(data.indexSize/2) : n;
        if(inputs<3 || (primitive==Primitive::List && inputs%3) ||
           (primitive!=Primitive::List && primitive!=Primitive::Strip && primitive!=Primitive::Fan)) return false;
        const unsigned count=primitive==Primitive::List ? inputs : (inputs-2)*3;
        if(count>Indices-indices) return false;

        auto& old=history[items];
        const auto* input=static_cast<const unsigned char*>(data.indices);
        const bool same=items<prior && old.vertex==vertices && old.vertices==n &&
            old.first==indices && old.inputs==inputs && old.indexed==!!input &&
            old.primitive==primitive && old.format==data.format;
        auto* raw=source+vertices*stride;
        auto* idx=sourceIndices+2*indices;
        const bool indexHit=same && (!input || !std::memcmp(idx,input,size_t(data.indexSize)));
        if(!indexHit && input) {
            for(unsigned i=0;i<inputs;++i) if(read(input,i)>=n) return false;
        }
        if(!same || std::memcmp(raw,data.vertices,size_t(data.size))) {
            if(!convert(mapped+vertices*stride,data.vertices,n)) {
                // A failed conversion might have touched any part of this
                // destination. Never reuse that suffix without rebuilding.
                prior=items;
                return false;
            }
            std::memcpy(raw,data.vertices,size_t(data.size));
        }
        if(!indexHit) {
            if(input) std::memcpy(idx,input,size_t(data.indexSize));
            unsigned char* dst=mapped+indexBase+indices*2;
            auto put=[&](unsigned i) {
                const uint16_t v=uint16_t(vertices+read(input,i));
                std::memcpy(dst,&v,2);
                dst+=2;
            };
            if(primitive==Primitive::List) {
                for(unsigned i=0;i<inputs;++i) put(i);
            } else {
                for(unsigned i=2;i<inputs;++i) {
                    if(primitive==Primitive::Fan) { put(0); put(i-1); }
                    else if(i&1) { put(i-1); put(i-2); }
                    else { put(i-2); put(i-1); }
                    put(i);
                }
            }
        }
        old={vertices,n,indices,inputs,!!input,primitive,data.format};
        range={indices,count};
        ++items;
        vertices+=n;
        indices+=count;
        return true;
    }

    // The host-coherent argument is final before queue submission. No
    // graphics state or resource handle is inherited from an older frame.
    Emit emit(unsigned char* mapped, Packet range, bool sameState) {
        const bool extend=open && sameState && last.first+last.count==range.first;
        if(extend) last.count+=range.count;
        else {
            last={range.count,1,range.first,0,0};
            ++commands;
        }
        open=true;
        const unsigned offset=commandBase+(commands-1)*unsigned(sizeof(Command));
        std::memcpy(mapped+offset,&last,sizeof(last));
        return {!extend,offset};
    }
};
}}
