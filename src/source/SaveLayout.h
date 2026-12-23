#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "StatsSerialization.h"
namespace gta2k_save {
inline int SimpleVariablesSize(const std::uint8_t* block,std::uint32_t length){
    for(int offset:{0xC0,0xBC}){
        if(length<std::uint32_t(offset+12))continue;
        std::uint32_t size,payload;
        std::memcpy(&size,block+offset,4);std::memcpy(&payload,block+offset+8,4);
        if(size>=8 && size<=length-offset-4 && payload==size-8 &&
           std::memcmp(block+offset+4,"SCR\0",4)==0)return offset;
    }
    return -1;
}
inline std::uint32_t Word(const std::uint8_t* data) {
    std::uint32_t value; std::memcpy(&value,data,4); return value;
}
// Outer file records contain one length-prefixed engine block. Check bounds
// before GetSaveType, conversion or any loader sees its data. Padding records
// follow the twenty game blocks and are checked by the checksum reader.
inline bool ValidBlock(unsigned index,const std::uint8_t* data,std::uint32_t length,bool upstate=false) {
    if (!data || length < 4 || length > (upstate?220000u:55000u) || length % 4) return false;
    if (!index) {
        const auto offset=SimpleVariablesSize(data,length);
        return offset>=0 && Word(data+offset)+std::uint32_t(offset)+4==length;
    }
    if (index >= 20) return true;
    const auto size=Word(data);
    if (size > length-4 || (size+3u)/4u*4u != length-4) return false;
    if (index == 17) return ValidStatsSize(size);
    if (index == 18) return size == 200;
    if (index == 16) return size >= 106; // fields actually read by LoadPlayerInfo
    if (index == 2 && size < 824) return false; // garage data inspected by GetSaveType
    if (upstate && index == 2 && size != 7724) return false;
    if (upstate && index == 7 && size != 19684) return false;
    if (upstate && index == 8 && size != 26008) return false;
    if (index == 6 && size != 1032 && size != 1160) return false;
    if (upstate && index == 6 && size != 1032) return false;
    const char* tag=nullptr;
    switch(index) {
        case 9: tag="RST"; if(size!=292)return false; break;
        case 10: tag="RDR"; if(size!=1544)return false; break;
        case 11: tag="ZNS"; if(upstate && size!=20128)return false; break;
        case 12: tag="GNG"; if(size!=152)return false; break;
        case 13: tag="CGN"; if(size!=(upstate?36028u:11548u))return false; break;
        case 15: tag="AUD"; break;
        case 19: tag="PTP"; if(size!=744)return false; break;
    }
    if (tag && (size < 8 || std::memcmp(data+4,tag,4) || Word(data+8)!=size-8)) return false;
    return true;
}
}
