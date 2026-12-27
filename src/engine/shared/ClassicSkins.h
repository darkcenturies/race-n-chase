#pragma once
#include <cstring>
namespace gta2k_skin {
struct ClassicSkin { const char* key; const char* atlas; const char* distinct=nullptr; };
// London mappings are the pack author's shared GTA 1 appearances, not new meshes.
inline constexpr ClassicSkin ClassicSkins[]={
    {"$$2d_bubba","bubba","bubba"},
    {"$$2d_divine","divine","divine"},
    {"$$2d_katie","katie"},
    {"$$2d_kivlov","kivlov","kivlov"},
    {"$$2d_mikki","mikki","mikki"},
    {"$$2d_travis","travis","travis"},
    {"$$2d_troy","troy","troy"},
    {"$$2d_ulryka","ulryka","ulryka"},
    {"$$2d_gbc","gbc"},
    {"$$2d_huang","huang"},
    {"$$2d_mike","mike"},
    {"$$2d_charles","kivlov"},
    {"$$2d_johnny","divine"},
    {"$$2d_maurice","bubba"},
    {"$$2d_mick","ulryka"},
    {"$$2d_rodney","troy"},
    {"$$2d_sid","travis"},
    {"$$2d_winston","katie"},
    {"$$2d_wolfie","mikki"},
};
inline const ClassicSkin* FindClassicSkin(const char* key) {
    if(key)for(const auto& skin:ClassicSkins)if(!std::strcmp(key,skin.key))return &skin;
    return nullptr;
}
}
