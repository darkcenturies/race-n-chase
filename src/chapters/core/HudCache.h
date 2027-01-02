#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Retain only the bytes read by the vertex/index fetcher. Projection,
// textures, clipping, target, blend, depth and draw order remain live.
namespace rnc { namespace hud {
enum class Format : unsigned { Raw, Screen };
struct Bytes {
    const void* vertices;
    uint64_t size;
    const void* indices;
    uint64_t indexSize;
    Format format;

    bool valid(unsigned capacity) const {
        return vertices && size && size <= capacity && (size % 4) == 0 &&
            indexSize <= capacity-size && (indexSize % 2) == 0 && !!indices == !!indexSize;
    }
};

enum class Result { Bypass, Upload, Reuse };

// One table per independently fenced slot. Never overwrite an entry that
// the current command stream can reference, even if its key changes.
template<unsigned Sets=256, unsigned Ways=2, unsigned Width=512>
class Table {
    static_assert(Sets && !(Sets & (Sets-1)) && Ways && Width && !(Width % 16), "Invalid cache shape");
    struct Entry {
        uint32_t used=0;
        unsigned size=0, indices=0;
        Format format=Format::Raw;
        bool uploaded=false;
        unsigned char bytes[Width];
    };
    Entry entries[Sets*Ways];
    uint32_t epoch=0;

    static unsigned word(const unsigned char* ptr) {
        uint32_t value;
        std::memcpy(&value,ptr,4);
        return value;
    }
    static unsigned hash(const Bytes& data) {
        // A few screen coordinates choose a set. Equality always checks every byte.
        const auto* p=static_cast<const unsigned char*>(data.vertices);
        uint32_t h=word(p)*0x9e3779b1u + word(p+data.size-4);
        h=(h ^ word(p+((data.size/8)*4)))*0x85ebca6bu;
        h^=unsigned(data.size)+unsigned(data.indexSize)*31u+unsigned(data.format);
        if (data.size>=8) h^=word(p+4);
        h=(h^(h>>16))*0x7feb352du;
        return (h^(h>>15)) & (Sets-1);
    }
public:
    static constexpr unsigned capacity=Sets*Ways*Width;
    void reset() {
        for(auto& e:entries) { e.used=0; e.size=0; e.uploaded=false; }
        epoch=0;
    }
    void begin() {
        if(++epoch==0) { reset(); epoch=1; }
    }
    Result find(const Bytes& data,unsigned& offset) {
        if(!epoch || !data.valid(Width)) return Result::Bypass;
        const unsigned base=hash(data)*Ways;
        unsigned free=Sets*Ways;
        for(unsigned i=base;i<base+Ways;++i) {
            auto& e=entries[i];
            if(e.size==data.size && e.indices==data.indexSize && e.format==data.format &&
               !std::memcmp(data.vertices,e.bytes,e.size) &&
               (!e.indices || !std::memcmp(data.indices,e.bytes+e.size,e.indices))) {
                if(!e.uploaded && e.used==epoch) return Result::Bypass;
                e.used=epoch;
                offset=i*Width;
                return e.uploaded ? Result::Reuse : Result::Upload;
            }
            if(e.used!=epoch && (free==Sets*Ways || e.used<entries[free].used)) free=i;
        }
        if(free==Sets*Ways) return Result::Bypass;
        // Observe one frame first. A transient effect takes the normal ring
        // path and never displaces a buffer already recorded this frame.
        auto& e=entries[free];
        e.size=unsigned(data.size);
        e.indices=unsigned(data.indexSize);
        e.format=data.format;
        e.used=epoch;
        e.uploaded=false;
        std::memcpy(e.bytes,data.vertices,e.size);
        if(e.indices) std::memcpy(e.bytes+e.size,data.indices,e.indices);
        return Result::Bypass;
    }
    void commit(unsigned offset) {
        if(offset<capacity && offset%Width==0 && entries[offset/Width].used==epoch)
            entries[offset/Width].uploaded=true;
    }
};
}}
