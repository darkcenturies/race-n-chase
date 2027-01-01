#pragma once

#include "CollectionFeatures.h"
#include "ModData.h"
#include <cstdint>
#include <filesystem>
#include <string>

namespace StoryLoadingSwitch {
// The same table defines the staged files, live switch and splash reader.
struct Catalog {
    std::string demo, demoFile, introFile, live;
    std::vector<std::string> slots;
    int original=0, converted=0;
};
inline const Catalog& Screens()
{
    static const auto screens=[] {
        Catalog c;
        for(const auto& row:ModData::Rows("loading")){
            if(row.size()==3 && row[0]=="size"){
                int original,converted;
                if(ModData::Integer(row[1],original) && ModData::Integer(row[2],converted) &&
                   original>0 && converted>0 && original<=64*1024*1024 && converted<=64*1024*1024){
                    c.original=original;
                    c.converted=converted;
                }
            }
            if(row.size()!=2 || row[1].empty() || row[1].size()>23 ||
               row[1].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)continue;
            if(row[0]=="story")c.slots.push_back(row[1]);
            if(row[0]=="demo" && c.demo.empty()){
                c.demo=row[1];
                c.demoFile="txd/"+c.demo+".txd";
                c.live="collection-live/beta-options/"+c.demo+".txd";
            }
            if(row[0]=="intro" && c.introFile.empty())c.introFile="txd/"+row[1]+".txd";
        }
        return c;
    }();
    return screens;
}

inline bool Numbered(const char* name)
{
    if(name)for(const auto& slot:Screens().slots)if(slot==name)return true;
    return false;
}

inline bool BlueAtLaunch()
{
    return CollectionFeatures::Component(ModData::MenuOwner("blue").c_str(), false);
}

inline std::filesystem::path alternate;
inline bool refresh = false;
inline int lastLoaded = -1;

inline bool Select(const std::filesystem::path& root, bool blue)
{
    if (!CollectionFeatures::SessionPolicy("StoryLoading") || CollectionFeatures::BetaLoading()) return false;
    std::filesystem::path folder;
    if (blue != BlueAtLaunch()) {
        if (ModData::MenuOwner("loading").empty()) return false;
        folder = root / "collection-live" / ModData::MenuOwner("loading") / (blue ? "on" : "off");
        std::error_code error;
        const auto& catalog=Screens();
        const int expected=blue ? catalog.converted : catalog.original;
        if(!expected || catalog.slots.empty())return false;
        for(const auto& slot:catalog.slots) {
            auto file=folder/(slot+".txd");
            if(std::filesystem::file_size(file,error)!=static_cast<std::uintmax_t>(expected) || error)
                return false;
        }
    }
    alternate = folder;
    // LoadSplash(nil) is used as a background throughout the menus.
    // Preserve that sprite until the next real numbered request.
    refresh = true;
    return true;
}
}
