#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cwchar>

namespace gta2k::firstperson {
inline float SafeOffset(float value){
    return std::isfinite(value)?(std::max)(-.3f,(std::min)(.3f,value)):0.f;
}
inline std::uint32_t SkinHash(const char* text,std::size_t limit){
    std::uint32_t hash=2166136261u;
    for(std::size_t i=0;i<limit && text[i];++i){
        unsigned char c=static_cast<unsigned char>(text[i]);
        if(c>='A' && c<='Z')c+=('a'-'A');
        hash=(hash^c)*16777619u;
    }
    return hash;
}
struct Offset {float x=0.f,y=0.f,z=0.f;};
inline Offset ParseOffset(const wchar_t* text){
    Offset result;
    if(!text)return {};
#ifdef _MSC_VER
    if(swscanf_s(text,L"%f,%f,%f",&result.x,&result.y,&result.z)!=3)return {};
#else
    if(std::swscanf(text,L"%f,%f,%f",&result.x,&result.y,&result.z)!=3)return {};
#endif
    result.x=SafeOffset(result.x);result.y=SafeOffset(result.y);result.z=SafeOffset(result.z);
    return result;
}
}
