#pragma once
#include <cstring>
namespace gta2k_skin {
struct DevelopmentSkin { const char* key; const char* stem; bool bitmap; };
inline constexpr DevelopmentSkin DevelopmentSkins[]={
    {"$$claudealpha","claude-alpha",false},
    {"$$claudealphav2","claude-alpha-version-2",true},
    {"$$claudehoodie1","claude-concept-hoodie-1",true},
    {"$$claudehoodie2","claude-concept-hoodie-2",true},
    {"$$claudejacket1","claude-concept-jacket-1",true},
    {"$$claudejacket2","claude-concept-jacket-2",true},
    {"$$claudehawaiian","claude-concept-hawaiian",true},
    {"$$claudesweater","claude-concept-sweater",true},
    {"$$claudesuit","claude-concept-suit",true},
    {"$$claudedive","claude-concept-dive",true},
};
inline const DevelopmentSkin* FindDevelopmentSkin(const char* key){
    if(key)for(const auto& row:DevelopmentSkins)if(!strcmp(key,row.key))return &row;
    return nullptr;
}
}
