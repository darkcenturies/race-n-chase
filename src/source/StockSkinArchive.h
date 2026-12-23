#pragma once
#include <cstdint>
#include <cstring>
namespace gta2k_skin {
struct Entry { std::uint32_t offset=0,sectors=0; };
inline bool ArchiveEntry(const std::uint8_t* data,std::uint32_t length,const char* name,Entry& result) {
    if(!data || length!=32)return false;
    const auto n=std::strlen(name);if(n>=24)return false;
    for(unsigned i=0;i<=n;++i){
        auto c=data[8+i];if(c>='A'&&c<='Z')c+='a'-'A';
        if(c!=std::uint8_t(name[i]))return false;
    }
    Entry entry;std::memcpy(&entry.offset,data,4);std::memcpy(&entry.sectors,data+4,4);
    if(!entry.offset || !entry.sectors || entry.sectors>4096 || entry.offset>0x7fffffffu/2048u)return false;
    result=entry;return true;
}
inline bool NovyTextureEntry(const std::uint8_t* data,std::uint32_t length,Entry& result) {
    return ArchiveEntry(data,length,"novy.txd",result);
}
}
