#pragma once
#include "TitleFeatures.h"
#include <set>

namespace WorldBindings {
inline const char* Owner(const char* role)
{
    return CollectionFeatures::FeatureOwner(role);
}

inline bool Retain(const char* model)
{
    static const auto names = [] {
        std::set<std::string,std::less<>> result;
        for (const auto& row : ModData::Rows("world"))
            if (row.size()==2 && row[0]=="near-lod" && !row[1].empty())
                result.insert(row[1]);
        return result;
    }();
    return model && names.count(model)!=0;
}

inline int HornIndex(int current,int count,int (*hook)(int,int,int)=nullptr)
{
    static const auto rules = [] {
        std::map<int,int> result;
        for (const auto& row : ModData::Rows("world")) {
            int from,to;
            if (row.size()==3 && row[0]=="horn" && ModData::Integer(row[1],from) &&
                ModData::Integer(row[2],to) && from>=0 && to>=0)
                result.emplace(from,to);
        }
        return result;
    }();
    auto it=rules.find(current);
    if (it==rules.end() || current>=count || it->second>=count) return current;
    int index=hook ? hook(current,current,it->second) : it->second;
    return index>=0 && index<count ? index : current;
}

inline bool CreditsTrack(const char* path)
{
    if (!path) return false;
    auto canonical=[](std::string value) {
        for (char& ch : value) {
            if (ch=='\\') ch='/';
            if (ch>='A' && ch<='Z') ch+='a'-'A';
        }
        return value;
    };
    for (const auto& row : ModData::Rows("missions"))
        if (row.size()==2 && row[0]=="credits-track" && !row[1].empty())
            return canonical(row[1])==canonical(path);
    return false;
}
}
