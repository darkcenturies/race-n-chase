#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
namespace gta2k_preview {
struct Key { std::array<float,4> rotation; float time; };
struct Track { std::string name; std::vector<Key> keys; };
// Read only the local idle clip. Never initialize or append to the campaign's
// global animation manager, which does not exist yet in the startup frontend.
inline std::vector<Track> ReadIdle(const std::vector<std::uint8_t>& data){
    std::size_t pos=0;
    auto need=[&](std::size_t n){if(n>data.size()-pos)throw std::runtime_error("Truncated preview IFP");};
    auto u32=[&](std::size_t p){std::uint32_t n;std::memcpy(&n,data.data()+p,4);return n;};
    auto header=[&](const char* kind){need(8);if(std::memcmp(data.data()+pos,kind,4))throw std::runtime_error("Unexpected preview IFP chunk");
        const auto n=u32(pos+4);pos+=8;need(n);return n;};
    auto leaf=[&](const char* kind){const auto n=header(kind);const auto start=pos;const auto aligned=(std::size_t(n)+3)&~std::size_t(3);
        need(aligned);pos+=aligned;return std::pair<std::size_t,std::size_t>{start,n};};
    auto name=[&](std::size_t at,std::size_t n){std::string s;for(std::size_t i=0;i<n&&data[at+i];++i)s+=char(data[at+i]);return s;};
    header("ANPK");const auto block=leaf("INFO");if(block.second<4)throw std::runtime_error("Missing preview animation count");
    const auto count=u32(block.first);if(count>5000)throw std::runtime_error("Excessive preview animation count");
    for(std::uint32_t i=0;i<count;++i){
        const auto label=leaf("NAME");const bool idle=name(label.first,label.second)=="idle_stance";
        header("DGAN");const auto info=leaf("INFO");if(info.second<4)throw std::runtime_error("Missing preview track count");
        const auto tracks=u32(info.first);if(tracks>128)throw std::runtime_error("Excessive preview track count");
        std::vector<Track> result;
        for(std::uint32_t j=0;j<tracks;++j){
            header("CPAN");const auto anim=leaf("ANIM");if(anim.second<32)throw std::runtime_error("Invalid preview track");
            const auto frames=u32(anim.first+28);if(frames>65535)throw std::runtime_error("Excessive preview key count");
            if(!frames)continue;
            need(8);const bool kr=!std::memcmp(data.data()+pos,"KR00",4),tr=!std::memcmp(data.data()+pos,"KRT0",4),sc=!std::memcmp(data.data()+pos,"KRTS",4);
            if(!kr&&!tr&&!sc)throw std::runtime_error("Unsupported preview keys");
            const auto keys=leaf(kr?"KR00":tr?"KRT0":"KRTS");const auto width=kr?5u:tr?8u:11u;
            if(keys.second!=std::size_t(frames)*width*4)throw std::runtime_error("Invalid preview key extent");
            if(!idle)continue;
            Track track{name(anim.first,24),{}};
            float previous=-1;
            for(std::uint32_t k=0;k<frames;++k){
                std::array<float,11> v{};std::memcpy(v.data(),data.data()+keys.first+k*width*4,width*4);
                const float t=v[width-1],norm=v[0]*v[0]+v[1]*v[1]+v[2]*v[2]+v[3]*v[3];
                if(!std::isfinite(t)||t<0||t<previous||!std::isfinite(norm)||norm<.5f||norm>1.5f)
                    throw std::runtime_error("Invalid preview rotation or time");
                // Native IFP rotation inversion; translations remain at the
                // model's own joint offsets so previews do not drift or shrink.
                track.keys.push_back({{-v[0],-v[1],-v[2],v[3]},t});previous=t;
            }
            if(track.keys.back().time<=0)throw std::runtime_error("Zero-length preview track");
            result.push_back(std::move(track));
        }
        if(idle){if(result.empty())throw std::runtime_error("Empty preview idle");return result;}
    }
    throw std::runtime_error("No idle_stance in local ped.ifp");
}
}
