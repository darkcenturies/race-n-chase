#pragma once
#include <cctype>
#include "UiPalette.h"
namespace gta2k_skin {
enum class SkinGroup { GTAIII, GTA1, London, Advance, ChinatownWars, Custom };
struct GroupColour { unsigned char r,g,b; };
inline constexpr GroupColour SkinGroupColours[]={
    {gta2k::UiYellowR,gta2k::UiYellowG,gta2k::UiYellowB}, // GTA III.
    {235,121,91},   // GTA 1: coral
    {117,196,143},  // London: green
    {104,170,229},  // Advance: blue
    {194,145,226},  // Chinatown Wars: purple
    {190,195,205},  // Loose custom skins: silver
};
struct SkinPresentation { const char* key; const char* label; SkinGroup group; };
// Player Setup order and names. Keys are persistent settings/asset identities:
// edit labels or move rows without renaming keys or model/texture files.
inline constexpr SkinPresentation SkinPresentations[]={
    {"$$\"\"","Claude",SkinGroup::GTAIII},
    {"$$claudeoriginal","Claude (Original)",SkinGroup::GTAIII},
    {"playa2","Claude (Alternate)",SkinGroup::GTAIII},
    {"$$claudeprison","Claude (Prison)",SkinGroup::GTAIII},
    {"$$claudebeta","Claude (Beta)",SkinGroup::GTAIII},
    {"$$claudealpha","Claude (Alpha)",SkinGroup::GTAIII},
    {"$$claudealphav2","Claude",SkinGroup::GTAIII},
    {"$$claudehoodie1","Claude (Hoodie 1)",SkinGroup::GTAIII},
    {"$$claudehoodie2","Claude (Hoodie 2)",SkinGroup::GTAIII},
    {"$$claudejacket1","Claude (Jacket 1)",SkinGroup::GTAIII},
    {"$$claudejacket2","Claude (Jacket 2)",SkinGroup::GTAIII},
    {"$$claudehawaiian","Claude (Hawaiian)",SkinGroup::GTAIII},
    {"$$claudesweater","Claude (Sweater)",SkinGroup::GTAIII},
    {"$$claudesuit","Claude (Suit)",SkinGroup::GTAIII},
    {"$$claudedive","Claude (Dive)",SkinGroup::GTAIII},
    {"$$claude1992","Claude (1992)",SkinGroup::GTAIII},
    {"$$novy","Tom Novy",SkinGroup::GTAIII},
    {"$$rdclaude","Claude (Prison Alpha)",SkinGroup::GTAIII},
    {"$$rdrobber","Robber (Alpha)",SkinGroup::GTAIII},
    {"$$rdbriefcase","Robber (Briefcase)",SkinGroup::GTAIII},
    {"$$mariaalpha","Maria (Alpha)",SkinGroup::GTAIII},
    {"$$rdluigi","Luigi (Alpha)",SkinGroup::GTAIII},
    {"$$catglasses","Catalina (Glasses)",SkinGroup::GTAIII},
    {"$$catrobber","Catalina",SkinGroup::GTAIII},
    {"$$catalina","Catalina (Original)",SkinGroup::GTAIII},
    {"$$catalinabeta","Catalina (Beta)",SkinGroup::GTAIII},
    {"$$catmodern","Catalina (Modern)",SkinGroup::GTAIII},
    {"$$catalina2001","Catalina (1992)",SkinGroup::GTAIII},
    {"$$catprison","Catalina (Prison 1)",SkinGroup::GTAIII},
    {"$$catalternate","Catalina (Alternate)",SkinGroup::GTAIII},
    {"$$catoutfit01","Catalina (Jacket 1)",SkinGroup::GTAIII},
    {"$$catoutfit02","Catalina (Jacket 2)",SkinGroup::GTAIII},
    {"$$catoutfit03","Catalina (Jacket 3)",SkinGroup::GTAIII},
    {"$$catoutfit04","Catalina (Jacket 4)",SkinGroup::GTAIII},
    {"$$catoutfit05","Catalina (Jacket 5)",SkinGroup::GTAIII},
    {"$$catoutfit06","Catalina (Jacket 6)",SkinGroup::GTAIII},
    {"$$catoutfit07","Catalina (Jacket 7)",SkinGroup::GTAIII},
    {"$$catoutfit08","Catalina (Jacket 8)",SkinGroup::GTAIII},
    {"$$catoutfit09","Catalina (Prison 2)",SkinGroup::GTAIII},
    {"$$catoutfit10","Catalina (Jacket 9)",SkinGroup::GTAIII},
    {"$$catoutfit11","Catalina (Jacket 10)",SkinGroup::GTAIII},
    {"$$catoutfit12","Catalina (Jacket 11)",SkinGroup::GTAIII},
    {"$$catoutfit13","Catalina (Jacket 12)",SkinGroup::GTAIII},
    {"$$2d_bubba","Bubba",SkinGroup::GTA1},
    {"$$2d_divine","Divine",SkinGroup::GTA1},
    {"$$2d_katie","Katie",SkinGroup::GTA1},
    {"$$2d_kivlov","Kivlov",SkinGroup::GTA1},
    {"$$2d_mikki","Mikki",SkinGroup::GTA1},
    {"$$2d_travis","Travis",SkinGroup::GTA1},
    {"$$2d_troy","Troy",SkinGroup::GTA1},
    {"$$2d_ulryka","Ulryka",SkinGroup::GTA1},
    {"$$2d_charles","Charles Jones",SkinGroup::London},
    {"$$2d_johnny","Johnny Hawthorn",SkinGroup::London},
    {"$$2d_maurice","Maurice Caine",SkinGroup::London},
    {"$$2d_mick","Mick Casey",SkinGroup::London},
    {"$$2d_rodney","Rodney Morash",SkinGroup::London},
    {"$$2d_sid","Sid Vacant",SkinGroup::London},
    {"$$2d_winston","Winston Henry",SkinGroup::London},
    {"$$2d_wolfie","Wolfie Vilans",SkinGroup::London},
    {"$$2d_mike","Mike",SkinGroup::Advance},
    {"$$2d_huang","Huang Lee",SkinGroup::ChinatownWars},
};
inline bool PresentationKeyMatches(const char* a,const char* b){
    if(!a||!b)return false;
    while(*a&&*b){
        if(std::tolower(static_cast<unsigned char>(*a++))!=std::tolower(static_cast<unsigned char>(*b++)))return false;
    }
    return *a==*b;
}
inline const char* SkinLabel(const char* key){
    for(const auto& row:SkinPresentations)if(PresentationKeyMatches(key,row.key))return row.label;
    return nullptr;
}
inline int SkinOrder(const char* key){
    for(int i=0;i<int(sizeof(SkinPresentations)/sizeof(SkinPresentations[0]));++i)
        if(PresentationKeyMatches(key,SkinPresentations[i].key))return i;
    return int(sizeof(SkinPresentations)/sizeof(SkinPresentations[0]));
}
inline GroupColour SkinColour(const char* key){
    for(const auto& row:SkinPresentations)if(PresentationKeyMatches(key,row.key))return SkinGroupColours[int(row.group)];
    return SkinGroupColours[int(SkinGroup::Custom)];
}
// Claude occupies the default row; retain the saved import key as an alias.
inline bool SkinVisible(const char* key){
    return !PresentationKeyMatches(key,"$$2d_gbc")&&!PresentationKeyMatches(key,"$$claudealphav2")
        && !PresentationKeyMatches(key,"$$rdrobber") && !PresentationKeyMatches(key,"$$rdbriefcase")
        && !PresentationKeyMatches(key,"$$mariaalpha") && !PresentationKeyMatches(key,"$$rdluigi");
}
inline bool SkinSelectable(const char* key){
    return SkinVisible(key);
}
enum class SkinRowState { None, InUse, Preview };
inline SkinRowState SkinStatus(const char* key,const char* applied,bool focused){
    if(!SkinSelectable(key))return SkinRowState::None;
    if(PresentationKeyMatches(key,applied))return SkinRowState::InUse;
    return focused?SkinRowState::Preview:SkinRowState::None;
}
template<class KeyAt> int SelectableSkinRow(int row,int count,int direction,KeyAt keyAt){
    if(count<=0)return 0;
    row=row<0?0:row>=count?count-1:row;
    const int step=direction<0?-1:1;
    for(int i=row;i>=0&&i<count;i+=step)if(SkinSelectable(keyAt(i)))return i;
    for(int i=row-step;i>=0&&i<count;i-=step)if(SkinSelectable(keyAt(i)))return i;
    return 0;
}
}
