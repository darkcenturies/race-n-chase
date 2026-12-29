// cl /nologo /EHsc /std:c++17 <repo>\tests\PlatformColour.cpp
#include <cassert>
#include "../src/engine/RncColourShader.h"

using namespace ColourHost;
static unsigned size=0;
static const unsigned char* payload=nullptr;
static const unsigned char* program(unsigned* bytes) {
    *bytes=size;
    return payload;
}

int main() {
    // Check bounds for instruction operands, metadata and the final token.
    assert(!complete({}));
    assert(!complete({0xfffe0300,0,0xffff}));
    assert(!complete({0xffff0300,0x02000001,0xffff}));
    assert(!complete({0xffff0300,0x0001fffe,0xffff}));
    assert(!complete({0xffff0300,0xffff,0xffff}));
    assert(complete({0xffff0300,0x0001fffe,0,0,0xffff}));

    Provider providers[]={
        {"Other","some-other-mod",nullptr},
        {"Missing","colour-shader-missing",nullptr},
        {"Camera","colour-shader-camera",nullptr},
        {nullptr,nullptr,nullptr}
    };
    bool enabled=false,accept=true;
    int lookups=0,creates=0,drops=0;
    auto select=[&] {
        return choose(providers,
            [&](const char*){return enabled;},
            [&](const char* stem,const char* symbol)->Program {
                ++lookups;
                assert(std::strcmp(stem,"Other"));
                assert(!std::strcmp(symbol,"RncColourShaderV1"));
                return std::strcmp(stem,"Camera") ? nullptr : program;
            },
            [&](void*)->void* {++creates; return accept ? &creates : nullptr;});
    };
    auto close=[&] {
        reset(providers,[&](void* shader){assert(shader==&creates); ++drops;});
    };

    // Disabled and unrelated providers are never queried, even if mapped.
    assert(!select() && !lookups);
    enabled=true;
    assert(!select() && lookups==2 && !creates);
    close();
    const std::uint32_t tokens[]={0xffff0300,0x02000001,0x800f0800,0xa0e40000,0xffff};
    payload=reinterpret_cast<const unsigned char*>(tokens);
    for (unsigned invalid:{3u,12u,65540u}) {
        size=invalid;
        assert(!select() && !creates);
        close();
    }
    size=sizeof(tokens);
    accept=false;
    assert(!select() && !select() && creates==1);
    close();
    assert(drops==0);
    accept=true;
    assert(select()==&creates && creates==2);
    enabled=false;
    assert(!select());
    enabled=true;
    assert(select()==&creates && creates==2);
    close();
    close();
    assert(drops==1);
    assert(select()==&creates && creates==3);
    close();
    assert(drops==2);
}
