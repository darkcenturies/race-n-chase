#include "AppearanceModule.h"
#include "OptionalMod.h"
#include "PreviewModule.h"
#include "../source/SkinPresentation.h"
#include <string>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>
#include <cstring>
#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
namespace {
std::filesystem::path root;bool alphaHead=true;
constexpr const char* Default="$$\"\"";
template<size_t N>bool Copy(char (&dst)[N],const std::string& text){if(text.size()>=N)return false;std::memcpy(dst,text.c_str(),text.size()+1);return true;}
bool Eq(const char* a,const char* b){return gta2k_skin::PresentationKeyMatches(a,b);}
Re3AppearanceAsset File(const std::string& path,bool rigid=false){Re3AppearanceAsset asset{};asset.kind=RE3_APPEARANCE_FILE;asset.rigid=rigid;Copy(asset.path,(root/path).string());return asset;}
Re3AppearanceAsset Archive(const std::string& name,bool rigid=false,const char* path="models/gta3"){auto asset=File(path,rigid);asset.kind=RE3_APPEARANCE_ARCHIVE;Copy(asset.entry,name);return asset;}
bool Present(const Re3AppearanceHost* host,const Re3AppearanceAsset& asset){return asset.kind && host && host->size>=sizeof(*host) && host->present && host->present(host->user,&asset);}
#include "StoryClaude.inc"
using SkinRule=std::vector<std::string>;
const std::vector<const SkinRule*>& SkinRules(){
    static const auto list=[]{
        std::vector<const SkinRule*> rows;
        for(const auto& r:ModData::Rows("outfits"))
            if(r.size()==13 && r[0]=="skin" && r[1].size()<32 && r[1].compare(0,2,"$$")==0)
                rows.push_back(&r);
        return rows;
    }();
    return list;
}
uint32_t Builtin(void*,const char* skin){
    if(!skin)return 0;
    if(Eq(skin,Default)||StoryChoice(skin))return 1;
    for(auto r:SkinRules())if(Eq(skin,(*r)[1].c_str()))return 1;
    return 0;
}
bool ProviderEnabled(const std::string& guard){
    if(guard=="-")return true;
    if(guard.empty())return false;
    if(guard.front()=='?')return OutfitStem(guard.substr(1)) && CampaignCollectionState(guard.c_str()+1)!=0;
    auto split=guard.find('|');
    auto id=guard.substr(0,split);
    if(!OutfitStem(id))return false;
    if(split!=std::string::npos && CampaignCollectionState(id.c_str())<0)id=guard.substr(split+1);
    return OutfitStem(id) && CampaignOptionalMod(id.c_str());
}
bool SkinPackEnabled(const char* skin){
    bool known=false;
    for(auto r:SkinRules())if(Eq(skin,(*r)[1].c_str())){
        if(ProviderEnabled((*r)[2]))return true;
        known=true;
    }
    return !known;
}

// Only plain model/texture names may be requested. No absolute paths,
// arbitrary folders, or relative traversal into another mod.
Re3AppearanceAsset OutfitAsset(const std::string& path,bool model,bool rigid=false){
    auto split=path.find('/');
    if(split==std::string::npos)return {};
    const auto owner=path.substr(0,split);
    auto file=path.substr(split+1);
    const bool generic=file.compare(0,8,"generic/")==0;
    if(generic)file.erase(0,8);
    const auto dot=file.rfind('.');
    if(dot==std::string::npos || !OutfitStem(file.substr(0,dot)))return {};
    const auto ext=file.substr(dot);
    if(model ? (ext!=".dff" && ext!=".rwmodel") : (ext!=".txd" && ext!=".rwtexture" && ext!=".bmp"))return {};
    if(owner=="@" && !generic && file.size()<32)return Archive(file,rigid);
    if(owner=="@generic" && !generic && ext==".bmp")return File("models/generic/"+file);
    if(!OutfitStem(owner))return {};
    return File("modloader/"+owner+"/models/"+(generic?"generic/":"")+file,rigid);
}

bool OutfitPlan(const SkinRule& r,const Re3AppearanceHost* host,bool preview,Re3AppearancePlan& p){
    const auto flags=","+r[7]+",";
    auto has=[&](const std::string& flag){return flags.find(","+flag+",")!=std::string::npos;};
    p.model=OutfitAsset(r[3],true,has("rigid"));
    if(!p.model.kind)return false;
    if(r[4]!="-"){
        p.model_textures=OutfitAsset(r[4],false);
        if(!p.model_textures.kind)return false;
    }
    if(has("prefer") && !Present(host,p.model) && !Present(host,p.model_textures))return false;
    p.skin_texture=r[5]=="="?p.model_textures:OutfitAsset(r[5],false);
    if(!p.skin_texture.kind)return false;
    p.bitmap=r[5].size()>4 && r[5].compare(r[5].size()-4,4,".bmp")==0;
    if((r[6]!="-" && !Copy(p.texture,r[6])) || (r[8]!="-" && !Copy(p.root_name,r[8])) ||
       (r[9]!="-" && !Copy(p.replace_texture,r[9])) || (r[10]!="-" && !Copy(p.texture_fallback,r[10])))return false;
    if(has("uniform"))p.flags|=RE3_APPEARANCE_UNIFORM_TEXTURE;
    if(has("named"))p.flags|=RE3_APPEARANCE_NAMED_TEXTURE;
    if(has("disarm"))p.flags|=RE3_APPEARANCE_REMOVE_GUN;
    if(has("empty"))p.flags|=RE3_APPEARANCE_EMPTY_LIMBS;
    if(has("validate"))p.flags|=RE3_APPEARANCE_VALIDATE_TEXTURES;
    if(preview && r[11]!="-" && ModData::Number(r[11],p.gaze_pitch) && std::abs(p.gaze_pitch)<=90.f)
        p.flags|=RE3_APPEARANCE_GAZE;
    if(alphaHead && r[12]!="-"){
        p.head_model=OutfitAsset(r[12]+".dff",true);
        p.head_textures=OutfitAsset(r[12]+".txd",false);
        if(!p.head_model.kind || !p.head_textures.kind)return false;
        p.flags|=RE3_APPEARANCE_ALPHA_HEAD;
    }
    return true;
}
uint32_t Plan(void*,const Re3AppearanceHost*,const char*,uint32_t,Re3AppearancePlan*);
uint32_t Available(void*,const Re3AppearanceHost* host,const char* skin){
    if(!Builtin(nullptr,skin))return 0;Re3AppearancePlan plan{};plan.size=sizeof(plan);
    if(!Plan(nullptr,host,skin,0,&plan))return 0;
    return Present(host,plan.model) && (!plan.model_textures.kind||Present(host,plan.model_textures)) && (!plan.skin_texture.kind||Present(host,plan.skin_texture));
}
uint32_t Plan(void*,const Re3AppearanceHost* host,const char* requested,uint32_t preview,Re3AppearancePlan* out) try {
    if(!requested||!out||out->size<sizeof(*out)||std::strlen(requested)>=64)return 0;
    const char* skin=requested;
    if(!SkinPackEnabled(skin))return 0;
    if(Eq(skin,Default)){
        for(const auto& row:ModData::Rows("outfits"))
            if(row.size()==2 && row[0]=="fallback" && !Eq(row[1].c_str(),Default) &&
                Available(nullptr,host,row[1].c_str())){skin=row[1].c_str();break;}
    }
    Re3AppearancePlan p{};p.size=sizeof(p);Copy(p.key,skin);
    if(const auto* choice=StoryChoice(skin)){StoryPlan(*choice,p);*out=p;return 1;}
    bool known=false;
    for(auto rule:SkinRules()){
        if(!Eq(skin,(*rule)[1].c_str()))continue;
        known=true;
        if(!ProviderEnabled((*rule)[2]))continue;
        auto candidate=p;
        if(OutfitPlan(*rule,host,preview!=0,candidate)){*out=candidate;return 1;}
    }
    if(known)return 0;
    // Unlisted user bitmaps use the game's own player rig.
    p.model=Archive("player.dff",true);
    p.flags=RE3_APPEARANCE_UNIFORM_TEXTURE;
    if(Eq(skin,Default)){p.skin_texture=File("models/generic/player.bmp");p.bitmap=1;}
    else p.flags|=RE3_APPEARANCE_NATIVE_TEXTURE;
    *out=p;return 1;
}catch(...){return 0;}
uint32_t Describe(void*,const char* key,Re3AppearanceChoice* out) try {
    if(!key||!out||out->size<sizeof(*out)||std::strlen(key)>=sizeof(out->key))return 0;
    Re3AppearanceChoice value{};value.size=sizeof(value);Copy(value.key,key);
    const auto* label=gta2k_skin::SkinLabel(key);Copy(value.label,label?label:key);
    value.visible=gta2k_skin::SkinVisible(key);value.selectable=gta2k_skin::SkinSelectable(key);value.order=gta2k_skin::SkinOrder(key);
    if(!Eq(key,Default))value.order+=uint32_t(StoryChoices().size());
    if(const auto* choice=StoryChoice(key)){Copy(value.label,choice->label);value.order=1+uint32_t(choice-StoryChoices().data());value.visible=value.selectable=1;}
    if(StoryActive())for(const auto& row:ModData::Rows("outfits"))
        if(row.size()==2 && row[0]=="hide" && Eq(key,row[1].c_str()))value.visible=value.selectable=0;
    if(Eq(key,"player") || !SkinPackEnabled(key))value.visible=value.selectable=0;
    const auto colour=gta2k_skin::SkinColour(key);value.r=colour.r;value.g=colour.g;value.b=colour.b;value.a=255;*out=value;return 1;
}catch(...){return 0;}
uint32_t Choice(void*,uint32_t index,Re3AppearanceChoice* out){
    if(index<StoryChoices().size())return Describe(nullptr,StoryChoices()[index].key.c_str(),out);
    index-=uint32_t(StoryChoices().size());
    const auto& items=gta2k_skin::SkinPresentations();
    return index<items.size()?Describe(nullptr,items[index].key,out):0;}
uint32_t Scene(void*,const Re3AppearanceHost* host,uint32_t operation,const char* model,const char* scene,const char* selected,Re3AppearancePlan* out) try {
    if(!out||out->size<sizeof(*out)||!model)return 0;
    const char* kind = operation==RE3_APPEARANCE_SCENE_HEAD ? "head" :
        operation==RE3_APPEARANCE_SCENE_PLAYER ? "player" :
        operation==RE3_APPEARANCE_DEFAULT_ACTOR ? "default" :
        operation==RE3_APPEARANCE_ACCOMPLICE ? "accomplice" :
        operation==RE3_APPEARANCE_SCENE_WEAPON ? "weapon" : nullptr;
    if(!kind)return 0;
    for(const auto& r:ModData::Rows("outfits")){
        if(r.size()!=8 || r[0]!="scene" || r[1]!=kind || !Eq(model,r[3].c_str()) ||
           (r[2]!="*" && (!scene || !Eq(scene,r[2].c_str())))) continue;
        if(r[5]=="plan"){
            if(operation!=RE3_APPEARANCE_SCENE_PLAYER && operation!=RE3_APPEARANCE_DEFAULT_ACTOR)return 0;
            return Plan(nullptr,host,r[4]=="@selected"?selected:r[4].c_str(),0,out);
        }
        if(!OutfitStem(r[4]) || r[4].size()>27 || r[5].size()>240 || r[5].compare(0,10,"modloader/") ||
           r[5].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/")!=std::string::npos)continue;
        Re3AppearancePlan p{};p.size=sizeof(p);
        if(operation==RE3_APPEARANCE_SCENE_HEAD){
            p.head_model=File(r[5]+"/"+r[4]+".rwmodel");
            p.head_textures=File(r[5]+"/"+r[4]+".rwtexture");
            if(!Present(host,p.head_model)||!Present(host,p.head_textures))return 0;
        }else{
            auto pair=[&](const char* path){
                p.model=Archive(r[4]+".dff",r[6]=="rigid",path);
                p.model_textures=Archive(r[4]+".txd",false,path);
                return Present(host,p.model) && Present(host,p.model_textures);
            };
            if(!pair(r[5].c_str()) && !pair("models/gta3"))return 0;
            if(r[7]=="textures")p.flags=RE3_APPEARANCE_VALIDATE_TEXTURES;
        }
        *out=p;
        return 1;
    }
    return 0;
}catch(...){return 0;}
uint32_t Neck(void*,const Re3AppearanceVertex* vertices,uint32_t vertexCount,const Re3AppearanceTriangle* triangles,uint32_t triangleCount,uint16_t* kept,uint32_t capacity){
    if(!vertices||!triangles||!kept||vertexCount!=169||triangleCount!=212||capacity<190)return 0;
    bool neck[169]{};unsigned neckCount=0;
    for(unsigned i=0;i<169;++i){const auto& p=vertices[i];neck[i]=p.x>.29f&&p.x<.47f&&p.y>.02f&&p.y<.17f&&p.z>-.07f&&p.z<.08f&&p.u>.50f&&p.u<.75f&&p.v>1.38f&&p.v<1.50f;neckCount+=neck[i];}
    if(neckCount!=19)return 0;uint16_t selected[212]{};uint32_t count=0;
    for(unsigned i=0;i<212;++i){const auto& t=triangles[i];if(t.a>=169||t.b>=169||t.c>=169)return 0;const bool any=neck[t.a]||neck[t.b]||neck[t.c],all=neck[t.a]&&neck[t.b]&&neck[t.c];if(any!=all)return 0;if(!all)selected[count++]=uint16_t(i);}
    if(count!=190)return 0;std::copy(selected,selected+count,kept);return count;
}
uint32_t Weapon(void*,const char* name){
    for(const auto& row:ModData::Rows("outfits"))
        if(row.size()==2 && row[0]=="weapon-material" && Eq(name,row[1].c_str()))return 1;
    return 0;
}
uint32_t SingleSample(void*){return 1;}
const Re3AppearanceService api{sizeof(api),1,nullptr,Builtin,Available,Plan,Choice,Describe,Scene,Neck,Weapon,SingleSample,CampaignPreviewAnimation,CampaignPreviewStep,CampaignPreviewPlace,CampaignPreviewHead};
}
void CampaignAppearanceStart(const std::filesystem::path& directory,CampaignAppearanceResolve lookup,void* user){root=directory;alphaHead=true;CampaignPreviewStart(directory,lookup,user);
#ifdef _WIN32
    auto ini=root/"gta-2k.ini";if(!std::filesystem::exists(ini))ini=root/"modloader/valkyrie-resources/gta-2k.ini";
    alphaHead=GetPrivateProfileIntW(L"Characters",L"DefaultAlphaHead",1,ini.c_str())!=0;
#endif
}
const Re3AppearanceService* CampaignAppearanceApi(){return &api;}
