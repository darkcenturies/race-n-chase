#pragma once
#include <cctype>
#if __has_include("ModData.h")
#include "ModData.h"
#else
#include "../../../core/ModData.h"
#endif
namespace gta2k_skin {
struct GroupColour { unsigned char r,g,b; };
struct SkinPresentation { const char* key; const char* label; const char* group; };
inline bool PresentationKeyMatches(const char* a,const char* b){
    if(!a||!b)return false;
    while(*a&&*b){
        if(std::tolower(static_cast<unsigned char>(*a++))!=std::tolower(static_cast<unsigned char>(*b++)))return false;
    }
    return *a==*b;
}
// Key strings are backed by the immutable table for the lifetime of the process.
inline const std::vector<SkinPresentation>& SkinPresentations(){
    static const auto list=[]{
        std::vector<SkinPresentation> result;
        for(const auto& row:ModData::Rows("outfits"))
            if(row.size()==4 && row[0]=="label" && !row[1].empty() && row[1].size()<32 && row[2].size()<96)
                result.push_back({row[1].c_str(),row[2].c_str(),row[3].c_str()});
        return result;
    }();
    return list;
}
inline const char* SkinLabel(const char* key){
    for(const auto& row:SkinPresentations())if(PresentationKeyMatches(key,row.key))return row.label;
    return nullptr;
}
inline int SkinOrder(const char* key){
    int i=0;
    for(const auto& row:SkinPresentations()){if(PresentationKeyMatches(key,row.key))break;++i;}
    return i;
}
inline GroupColour SkinColour(const char* key){
    const char* group="Custom";
    for(const auto& row:SkinPresentations())if(PresentationKeyMatches(key,row.key)){group=row.group;break;}
    for(const auto& row:ModData::Rows("outfits")){
        if(row.size()!=5 || row[0]!="colour" || row[1]!=group)continue;
        int r,g,b;
        if(ModData::Integer(row[2],r) && ModData::Integer(row[3],g) && ModData::Integer(row[4],b) &&
           r>=0 && r<=255 && g>=0 && g<=255 && b>=0 && b<=255)
            return {static_cast<unsigned char>(r),static_cast<unsigned char>(g),static_cast<unsigned char>(b)};
    }
    return {255,255,255};
}
inline bool SkinVisible(const char* key){
    for(const auto& row:ModData::Rows("outfits"))
        if(row.size()==2 && row[0]=="hidden" && PresentationKeyMatches(key,row[1].c_str()))return false;
    return true;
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
