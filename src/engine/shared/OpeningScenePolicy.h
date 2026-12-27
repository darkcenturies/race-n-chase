#pragma once
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstdlib>
namespace gta2k::campaign {
// The shared launcher sets this before loading the campaign module.
inline bool UsesRetailStory()
{
    static const bool retail = [] {
        const auto* value = std::getenv("GTA_COLLECTION_RETAIL_STORY");
        return value && value[0] == '1' && value[1] == '\0';
    }();
    return retail;
}
// The retail PC script also has a 108797-byte main section. Only enable
// campaign mission hooks when the launcher actually selected a custom story.
inline bool SupportedMainSize(uint32_t size){
    return !UsesRetailStory() && (size==108797 || size==126304);
}
// Set by the existing script-command observer and consumed on the engine thread.
inline unsigned openingWeatherEvent=0;
inline bool openingBankRain=false;
// The opening set sits below the integrated Upstate map. Hide only the
// overhead static world while that specific cutscene is active; no entity or
// collision state is mutated and visibility returns automatically afterward.
inline bool BankWorldEntityVisible(bool bank,int model,float x,float y,float z){
    if(!bank || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))return true;
    if(model>=3465 && model<=5400)return false;
    return !(x>=-1200.f && x<=100.f && y>=400.f && y<=1800.f && z>80.f);
}
inline void ObserveOpeningCommand(const char* name,uint32_t mainSize,uint32_t missionBase,uint32_t ip){
    if(!name || !SupportedMainSize(mainSize) || ip<missionBase)return;
    constexpr char eight[]="EIGHT";bool handoff=true;
    for(unsigned i=0;i<5;++i)if(std::toupper(static_cast<unsigned char>(name[i]))!=eight[i])handoff=false;
    if(handoff && name[5]==0 && openingBankRain && ip-missionBase<8639){openingWeatherEvent=2;return;}
    constexpr char expected[]="INTRO";
    for(unsigned i=0;i<5;++i)if(std::toupper(static_cast<unsigned char>(name[i]))!=expected[i])return;
    if(name[5])return;
    const auto relative=ip-missionBase;
    if(relative==285)openingWeatherEvent=1;
    else if(relative==2906)openingWeatherEvent=2;
}
struct OpeningFireSchedule {
    uint32_t next=0;bool active=false;
    bool Refresh(uint32_t now,bool present){
        if(!present){active=false;return false;}
        if(!active){active=true;next=now;}
        if(int32_t(now-next)<0)return false;
        next=now+6000;return true;
    }
};
}
