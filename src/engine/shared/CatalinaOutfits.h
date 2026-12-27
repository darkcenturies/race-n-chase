#pragma once
#include <cstring>
namespace gta2k_skin {
struct CatalinaOutfit { const char* key; const char* model; const char* bitmap; };
inline constexpr CatalinaOutfit CatalinaOutfits[]={
    {"$$catprison","catalina-prison",nullptr},
    {"$$catalternate","catalina-alternate",nullptr},
    {"$$catoutfit01","catalina-outfit","blackcombats"},
    {"$$catoutfit02","catalina-outfit","blackcombats2"},
    {"$$catoutfit03","catalina-outfit","blackcombats3"},
    {"$$catoutfit04","catalina-outfit","blackcombats4"},
    {"$$catoutfit05","catalina-outfit","blackcombats5"},
    {"$$catoutfit06","catalina-outfit","blackcombats6"},
    {"$$catoutfit07","catalina-outfit","blackcombats7"},
    {"$$catoutfit08","catalina-outfit","blackcombats8"},
    {"$$catoutfit09","catalina-outfit","blackcombats9"},
    {"$$catoutfit10","catalina-outfit","blackcombats10"},
    {"$$catoutfit11","catalina-outfit","blackcombats11"},
    {"$$catoutfit12","catalina-outfit","blackcombats12"},
    {"$$catoutfit13","catalina-outfit","blackcombats13"},
};
inline const CatalinaOutfit* FindCatalinaOutfit(const char* key){
    if(key)for(const auto& row:CatalinaOutfits)if(!strcmp(key,row.key))return &row;
    return nullptr;
}
}
