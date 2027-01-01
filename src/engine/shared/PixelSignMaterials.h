#pragma once
#include "ModData.h"
#include "CollectionFeatures.h"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace gta2k_pixel {
struct SignRule {
    std::string texture;
    int model;
    float emission;
};

inline float SignEmission(const char* texture, int model)
{
    if (!texture || !*texture) return 0.f;
    static const auto rules=[] {
        std::vector<SignRule> result;
        for (const auto& row : ModData::Rows("world")) {
            if ((row.size()!=4 && row.size()!=5) || row[0]!="sign" || row[1].empty()) continue;
            if (row.size()==5 && !CollectionFeatures::Enabled(row[4].c_str())) continue;
            SignRule rule{row[1],-1,0.f};
            if (ModData::Integer(row[2],rule.model) && rule.model>=-1 &&
                ModData::Number(row[3],rule.emission)) result.push_back(rule);
        }
        std::stable_sort(result.begin(),result.end(),[](const SignRule& a,const SignRule& b){
            return _stricmp(a.texture.c_str(),b.texture.c_str())<0;
        });
        return result;
    }();

    // A streamed texture may be recycled at the same address. Cache its name,
    // never its pointer, and always evaluate model-specific emission separately.
    struct Entry { char name[33]{}; size_t first{},end{}; };
    static thread_local Entry entries[1021]{};
    auto& hit=entries[(reinterpret_cast<std::uintptr_t>(texture)>>4)%1021];
    if (std::strcmp(hit.name,texture)) {
        const auto length=std::strlen(texture);
        if (length>=sizeof hit.name) return 0.f;
        std::memcpy(hit.name,texture,length+1);
        auto first=std::lower_bound(rules.begin(),rules.end(),texture,
            [](const SignRule& rule,const char* name){ return _stricmp(rule.texture.c_str(),name)<0; });
        hit.first=hit.end=first-rules.begin();
        while (hit.end<rules.size() && !_stricmp(rules[hit.end].texture.c_str(),texture)) ++hit.end;
    }
    for (size_t i=hit.first; i<hit.end; ++i)
        if (rules[i].model==-1 || rules[i].model==model) return rules[i].emission;
    return 0.f;
}
}
