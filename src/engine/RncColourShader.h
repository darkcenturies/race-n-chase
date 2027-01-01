#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

// A pack binds a trusted module stem through native-module in resources.tsv to a
// component ID beginning "colour-shader-". Its optional C export is
//
// RNC_EXPORT const unsigned char* RncColourShaderV1(unsigned* byteCount);
//
// Return a static compiled D3D9 ps_2_0 or ps_3_0 program. s0 is the world
// frame before the HUD, TEXCOORD0 is its UV. c12 = game hour, daylight
// (0..1), pixel width and pixel height. The engine owns every GPU handle.
// The first active valid provider in pack order wins when E3 is off.
namespace ColourHost {
using Program = const unsigned char* (*)(unsigned*);

struct Provider {
    const char* stem;
    const char* id;
    const wchar_t* path;
    bool tried=false;
    void* shader=nullptr;
};

// Check the byte bounds before passing a pointer to the lengthless D3D9
// API. The device still validates the instructions and shader capabilities.
inline bool complete(const std::vector<std::uint32_t>& words) {
    if (words.size()<3 || (words[0]!=0xffff0200u && words[0]!=0xffff0300u)) return false;
    for (size_t i=1;i<words.size();) {
        auto token=words[i++];
        if (token==0xffffu) return i==words.size();
        if (token&0x80000000u) return false;
        if ((token&0xffffu)==0xfffeu) i+=(token>>16)&0x7fffu;
        else i+=(token>>24)&15u;
    }
    return false;
}

template<class Enabled,class Resolve,class Create>
void* choose(Provider* providers,Enabled enabled,Resolve resolve,Create create) {
    constexpr char prefix[]="colour-shader-";
    for (auto* p=providers;p->stem;++p) {
        if (std::strncmp(p->id,prefix,sizeof(prefix)-1) || !p->id[sizeof(prefix)-1] ||
            !enabled(p->id)) continue;
        if (!p->tried) {
            p->tried=true;
            const auto code=resolve(p->stem,"RncColourShaderV1");
            if (!code) continue;
            unsigned bytes=0;
            const auto source=code(&bytes);
            if (!source || !bytes || bytes%4 || bytes>65536) continue;
            std::vector<std::uint32_t> words(bytes/4);
            std::memcpy(words.data(),source,bytes);
            if (complete(words)) p->shader=create(words.data());
        }
        if (p->shader) return p->shader;
    }
    return nullptr;
}

template<class Destroy>
void reset(Provider* providers,Destroy destroy) {
    for (auto* p=providers;p->stem;++p) {
        if (p->shader) destroy(p->shader);
        p->shader=nullptr;
        p->tried=false;
    }
}
}
