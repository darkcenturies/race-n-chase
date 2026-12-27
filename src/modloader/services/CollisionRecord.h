#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace re3col {
// COL1 stores five counts in four-byte slots; this engine consumes signed
// 16-bit counts. Bound allocation by that format, not the shared work buffer.
constexpr uint32_t MaxRecordBytes = 24 + 40 + 5*4 + 32767*(20+24+28+12+16);
enum class Result { End, Record, Invalid };
inline uint32_t Word(const uint8_t* p){uint32_t n;std::memcpy(&n,p,4);return n;}
inline bool Valid(const std::vector<uint8_t>& bytes){
    if(bytes.size()<84 || !std::memchr(bytes.data(),0,22))return false;
    size_t offset=64;uint32_t vertices=0;
    const uint32_t strides[]={20,24,28,12,16};
    for(unsigned group=0;group<5;++group){
        if(offset+4>bytes.size())return false;
        const auto count=Word(bytes.data()+offset);offset+=4;
        if(count>32767 || count>(bytes.size()-offset)/strides[group])return false;
        if(group==3)vertices=count;
        if(group==4)for(uint32_t i=0;i<count;++i)
            for(unsigned corner=0;corner<3;++corner)
                if(Word(bytes.data()+offset+i*16+corner*4)>=vertices)return false;
        offset+=size_t(count)*strides[group];
    }
    return true;
}
template<class Read> Result Next(Read read,std::vector<uint8_t>& bytes){
    uint8_t header[8];const auto got=read(header,8);
    if(got==0)return Result::End;
    if(got!=8 || std::memcmp(header,"COLL",4))return Result::Invalid;
    const auto size=Word(header+4);
    if(size<84 || size>MaxRecordBytes)return Result::Invalid;
    bytes.resize(size);
    if(read(bytes.data(),size)!=size || !Valid(bytes))return Result::Invalid;
    return Result::Record;
}
}
