#include "AppearanceModule.h"
#include "OptionalMod.h"
#include "PreviewModule.h"
#include "../source/ClassicSkins.h"
#include "../source/DevelopmentSkins.h"
#include "../source/CatalinaOutfits.h"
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
Re3AppearanceAsset Mod(const char* folder,const std::string& file,bool rigid=false){
    const std::string name=folder;
    const auto runtime=name=="romaniandavid"?"romaniandavid-alpha-assets":name=="beta-claude"?"valkyrie-beta-character-pack":"valkyrie-"+name;
    return File(std::string("modloader/")+runtime+"/models/"+file,rigid);
}
Re3AppearanceAsset Archive(const std::string& name,bool rigid=false,const char* path="models/gta3"){auto asset=File(path,rigid);asset.kind=RE3_APPEARANCE_ARCHIVE;Copy(asset.entry,name);return asset;}
bool Present(const Re3AppearanceHost* host,const Re3AppearanceAsset& asset){return asset.kind && host && host->size>=sizeof(*host) && host->present && host->present(host->user,&asset);}
#include "StoryClaude.inc"
uint32_t Builtin(void*,const char* skin){
    if(StoryChoice(skin))return 1;
    return skin && (gta2k_skin::FindCatalinaOutfit(skin)||gta2k_skin::FindDevelopmentSkin(skin)||gta2k_skin::FindClassicSkin(skin)||Eq(skin,Default)||Eq(skin,"$$claudeoriginal")||Eq(skin,"$$novy")||Eq(skin,"$$claude1992")||Eq(skin,"$$claudeprison")||Eq(skin,"$$claudebeta")||Eq(skin,"$$mariaalpha")||Eq(skin,"$$rdluigi")||Eq(skin,"$$rdclaude")||Eq(skin,"$$rdrobber")||Eq(skin,"$$rdbriefcase")||Eq(skin,"$$catglasses")||Eq(skin,"$$catrobber")||Eq(skin,"$$catalina")||Eq(skin,"$$catalina2001")||Eq(skin,"$$catmodern")||Eq(skin,"$$catalinabeta"));
}
bool SkinPackEnabled(const char* skin){
    if(Eq(skin,"$$catmodern"))return CampaignOptionalMod("valkyrie-modern-catalina");
    if(Eq(skin,"$$catrobber") && CampaignCollectionState("valkyrie-alpha-bank")==0)return false;
    if(gta2k_skin::FindCatalinaOutfit(skin))return CampaignOptionalMod("valkyrie-catalina-outfits");
    if(Eq(skin,"$$catalina2001") && CampaignCollectionState("g2k-sa-catalina")>=0)return CampaignOptionalMod("g2k-sa-catalina");
    if(Eq(skin,"$$claude1992") || Eq(skin,"$$catalina2001"))return CampaignOptionalMod("valkyrie-sa-characters");
    if(Eq(skin,"$$catalinabeta") && CampaignCollectionState("g2k-beta-catalina")>=0)return CampaignOptionalMod("g2k-beta-catalina");
    if(Eq(skin,"$$claudebeta") || Eq(skin,"$$catalinabeta"))return CampaignOptionalMod("valkyrie-beta-character-pack");
    if(const auto* classic=gta2k_skin::FindClassicSkin(skin)){
        const bool shared=CampaignOptionalMod("valkyrie-classic-skins");
        return shared || (classic->distinct && CampaignOptionalMod("valkyrie-gta1-protagonists"));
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
        if(Available(nullptr,host,"$$claudealphav2"))skin="$$claudealphav2";
        else if(Available(nullptr,host,"$$claudealpha"))skin="$$claudealpha";
    }
    Re3AppearancePlan p{};p.size=sizeof(p);Copy(p.key,skin);
    if(const auto* choice=StoryChoice(skin)){StoryPlan(*choice,p);*out=p;return 1;}
    const auto* outfit=gta2k_skin::FindCatalinaOutfit(skin);const auto* development=gta2k_skin::FindDevelopmentSkin(skin);const auto* classic=gta2k_skin::FindClassicSkin(skin);
    const bool catalina=Eq(skin,"$$catglasses")||Eq(skin,"$$catrobber")||Eq(skin,"$$catalina")||Eq(skin,"$$catalina2001")||Eq(skin,"$$catalinabeta");
    if(outfit){
        p.model=Mod("catalina-outfits",std::string(outfit->model)+".dff");p.model_textures=Mod("catalina-outfits",std::string(outfit->model)+".txd");
        p.skin_texture=outfit->bitmap?Mod("catalina-outfits",std::string(outfit->bitmap)+".bmp"):p.model_textures;p.bitmap=outfit->bitmap!=nullptr;
        Copy(p.texture,"blackcombats");Copy(p.replace_texture,"blackcombats");Copy(p.root_name,"2d-ped");p.flags=RE3_APPEARANCE_NAMED_TEXTURE|RE3_APPEARANCE_REMOVE_GUN;
    }else if(development){
        p.model=Mod("development-claude",std::string(development->stem)+".dff");p.bitmap=development->bitmap;
        p.skin_texture=Mod("development-claude",std::string(development->stem)+(development->bitmap?".bmp":".txd"));
        if(!development->bitmap){p.model_textures=p.skin_texture;Copy(p.texture,"player128_8bit");}else p.flags|=RE3_APPEARANCE_UNIFORM_TEXTURE;
        if(Eq(skin,"$$claudealphav2")&&alphaHead){p.flags|=RE3_APPEARANCE_ALPHA_HEAD;p.head_model=Mod("development-claude","claude-alpha.dff");p.head_textures=Mod("development-claude","claude-alpha.txd");}
    }else if(classic){
        if(CampaignOptionalMod("valkyrie-classic-skins")){
            p.model=Mod("classic-skins","2d-player.dff");p.model_textures=Mod("classic-skins",std::string("2d-")+classic->atlas+".txd");Copy(p.texture,"player");
        }
        if(classic->distinct && CampaignOptionalMod("valkyrie-gta1-protagonists")){const auto dff=Mod("gta1-protagonists",std::string("g1-")+classic->distinct+".dff"),txd=Mod("gta1-protagonists",std::string("g1-")+classic->distinct+".txd");
            if(Present(host,dff)||Present(host,txd)){p.model=dff;p.model_textures=txd;Copy(p.texture,classic->distinct);}}
        if(!p.model.kind)return 0;
        p.skin_texture=p.model_textures;p.flags|=RE3_APPEARANCE_UNIFORM_TEXTURE;
    }else if(Eq(skin,"$$catmodern")){
        p.model=Mod("modern-catalina","cat.dff");
        p.model_textures=Mod("modern-catalina","cat.txd");
        p.skin_texture=p.model_textures;
        Copy(p.texture,"cat");
        Copy(p.root_name,"gta2k_hq_cat");
    }else if(Eq(skin,"$$claude1992")||Eq(skin,"$$catalina2001")){
        const bool cat=Eq(skin,"$$catalina2001");p.model=Mod("sa-characters",cat?"cat.dff":"player.dff");p.model_textures=Mod("sa-characters",cat?"cat.txd":"player.txd");
        p.skin_texture=cat?p.model_textures:Mod("sa-characters","generic/player.bmp");p.bitmap=!cat;Copy(p.texture,"cat");Copy(p.root_name,cat?"gta2k_hq_cat":"gta2k_hq_player");
        if(!cat)p.flags|=RE3_APPEARANCE_UNIFORM_TEXTURE;
    }else if(Eq(skin,"$$rdrobber")||Eq(skin,"$$rdbriefcase")){
        const bool briefcase=Eq(skin,"$$rdbriefcase");
        p.model=Mod("romaniandavid",briefcase?"robber-briefcase.rwmodel":"robber-alpha.rwmodel",true);
        p.model_textures=Mod("romaniandavid",briefcase?"robber-briefcase.rwtexture":"robber-alpha.rwtexture");
        p.skin_texture=p.model_textures;Copy(p.texture,"robber1");p.flags|=RE3_APPEARANCE_VALIDATE_TEXTURES;
        if(!briefcase)p.flags|=RE3_APPEARANCE_REMOVE_GUN;
    }else if(Eq(skin,"$$rdclaude")||Eq(skin,"$$catglasses")){
        const bool glasses=Eq(skin,"$$catglasses");
        p.model=Mod("romaniandavid",glasses?"catalina-glasses.rwmodel":"claude-alpha.rwmodel",true);
        p.model_textures=Mod("romaniandavid",glasses?"catalina-glasses.rwtexture":"claude-alpha.rwtexture");
        p.skin_texture=p.model_textures;Copy(p.texture,glasses?"cat128":"face-test");p.flags|=RE3_APPEARANCE_VALIDATE_TEXTURES;
    }else if(Eq(skin,"$$rdluigi")){
        p.model=Mod("romaniandavid","luigi-alpha.rwmodel",true);p.model_textures=Mod("romaniandavid","luigi-alpha.rwtexture");
        p.skin_texture=p.model_textures;Copy(p.texture,"template64_2");p.flags|=RE3_APPEARANCE_VALIDATE_TEXTURES;
    }else if(Eq(skin,"$$mariaalpha")){
        p.model=Mod("romaniandavid","maria-alpha.rwmodel",true);p.model_textures=Mod("romaniandavid","maria-alpha.rwtexture");
        p.skin_texture=p.model_textures;Copy(p.texture,"maria128");p.flags|=RE3_APPEARANCE_VALIDATE_TEXTURES;
    }else if(Eq(skin,"$$catrobber")){
        p.model=Mod("alpha-bank","catalina-robber.dff");p.model_textures=Mod("alpha-bank","catalina-robber.txd");p.skin_texture=p.model_textures;Copy(p.texture,"alpha_native_chest");p.flags|=RE3_APPEARANCE_EMPTY_LIMBS;
    }else if(catalina){
        p.model=Eq(skin,"$$catalinabeta")?Mod("beta-claude","catalina-beta.dff",true):Archive("cat.dff",true);
        p.model_textures=Archive("cat.txd");p.skin_texture=p.model_textures;Copy(p.texture,"cat128");p.flags|=RE3_APPEARANCE_VALIDATE_TEXTURES;
    }else{
        p.model=Eq(skin,"$$claudebeta")?Mod("beta-claude","claude-beta.dff",true):Archive(Eq(skin,"$$novy")?"novy.dff":Eq(skin,"$$claudeprison")?"playerp.dff":"player.dff",true);
        p.flags|=RE3_APPEARANCE_UNIFORM_TEXTURE;
        if(Eq(skin,"$$novy")){p.skin_texture=Archive("novy.txd");Copy(p.texture,"Novy");Copy(p.texture_fallback,"novy");}
        else if(Eq(skin,"$$claudeprison")){p.skin_texture=Archive("playerp.txd");Copy(p.texture,"playa_prison");}
        else if(Builtin(nullptr,skin)){p.skin_texture=Eq(skin,"$$claudebeta")?Mod("beta-claude","claude-beta.bmp"):File("models/generic/player.bmp");p.bitmap=1;}
        else p.flags|=RE3_APPEARANCE_NATIVE_TEXTURE;
    }
    if(preview&&(outfit||catalina)){p.flags|=RE3_APPEARANCE_GAZE;p.gaze_pitch=outfit?20.f:0.f;}
    *out=p;return 1;
}catch(...){return 0;}
uint32_t Describe(void*,const char* key,Re3AppearanceChoice* out) try {
    if(!key||!out||out->size<sizeof(*out)||std::strlen(key)>=sizeof(out->key))return 0;
    Re3AppearanceChoice value{};value.size=sizeof(value);Copy(value.key,key);
    const auto* label=gta2k_skin::SkinLabel(key);Copy(value.label,label?label:key);
    value.visible=gta2k_skin::SkinVisible(key);value.selectable=gta2k_skin::SkinSelectable(key);value.order=gta2k_skin::SkinOrder(key);
    if(!Eq(key,Default))value.order+=uint32_t(StoryChoices().size());
    if(const auto* choice=StoryChoice(key)){Copy(value.label,choice->label);value.order=1+uint32_t(choice-StoryChoices().data());value.visible=value.selectable=1;}
    if(StoryActive() && (Eq(key,"$$claudealpha") || Eq(key,"$$claudealphav2") || Eq(key,"$$claudebeta") || Eq(key,"$$storyv2") || Eq(key,"$$claudeprison") || Eq(key,"$$rdclaude") || Eq(key,"$$catprison")))value.visible=value.selectable=0;
    if(Eq(key,"player") || !SkinPackEnabled(key))value.visible=value.selectable=0;
    const auto colour=gta2k_skin::SkinColour(key);value.r=colour.r;value.g=colour.g;value.b=colour.b;value.a=255;*out=value;return 1;
}catch(...){return 0;}
uint32_t Choice(void*,uint32_t index,Re3AppearanceChoice* out){
    if(index<StoryChoices().size())return Describe(nullptr,StoryChoices()[index].key.c_str(),out);
    index-=uint32_t(StoryChoices().size());
    return index<std::size(gta2k_skin::SkinPresentations)?Describe(nullptr,gta2k_skin::SkinPresentations[index].key,out):0;}
uint32_t Scene(void*,const Re3AppearanceHost* host,uint32_t operation,const char* model,const char* scene,const char* selected,Re3AppearancePlan* out) try {
    if(!out||out->size<sizeof(*out)||!model)return 0;
    if(operation==RE3_APPEARANCE_SCENE_HEAD){
        if(!Eq(scene,"BET"))return 0;
        const char* name=Eq(model,"miguel")?"miguel":nullptr;
        if(!name)return 0;
        Re3AppearancePlan p{};p.size=sizeof(p);
        p.head_model=Mod("opening-masks",std::string(name)+".rwmodel");
        p.head_textures=Mod("opening-masks",std::string(name)+".rwtexture");
        if(!Present(host,p.head_model)||!Present(host,p.head_textures))return 0;
        *out=p;return 1;
    }
    if(operation==RE3_APPEARANCE_SCENE_PLAYER){
        // The owner's authored Catalina owns its body, head and matching TXD
        // in every story scene. Mark the complete appearance as selected so
        // the original separate CATH actor cannot cover its embedded head.
        if(Eq(model,"cat")||Eq(model,"cat_bet"))return Plan(nullptr,host,"$$catrobber",0,out);
        // The bank robbery has a fixed masked Claude, independent of the
        // gameplay outfit. Its weapon remains the existing scene attachment.
        if(Eq(scene,"BET") && Eq(model,"playerx"))return Plan(nullptr,host,"$$rdrobber",0,out);
        if(Eq(scene,"JB") && Eq(model,"playerp"))return Plan(nullptr,host,"$$rdclaude",0,out);
        if(!(Eq(model,"player")||Eq(model,"playerp")||Eq(model,"playerx"))||!Plan(nullptr,host,selected,0,out))return 0;
        return 1;
    }
    if(operation==RE3_APPEARANCE_DEFAULT_ACTOR){
        if(!Eq(model,"cat")&&!Eq(model,"cat_bet"))return 0;
        return Plan(nullptr,host,"$$catrobber",0,out);
    }
    // The two bridge attackers are Yakuza only in the JB cutscene. Their
    // gameplay gang models contain a full clump followed by an unrelated LOD.
    if(operation==RE3_APPEARANCE_ACCOMPLICE&&Eq(scene,"JB")&&(Eq(model,"col1")||Eq(model,"col2"))){
        const auto stem=Eq(model,"col1")?"gang07":"gang08";
        Re3AppearancePlan p{};p.size=sizeof(p);
        p.model=Archive(std::string(stem)+".dff",false,"modloader/valkyrie-base/shared/models/gta3d");
        p.model_textures=Archive(std::string(stem)+".txd",false,"modloader/valkyrie-base/shared/models/gta3d");
        if(!Present(host,p.model)||!Present(host,p.model_textures)){p.model=Archive(std::string(stem)+".dff",false);p.model_textures=Archive(std::string(stem)+".txd");}
        if(!Present(host,p.model)||!Present(host,p.model_textures))return 0;
        p.flags=RE3_APPEARANCE_VALIDATE_TEXTURES;*out=p;return 1;
    }
    if(operation==RE3_APPEARANCE_SCENE_WEAPON&&Eq(scene,"JB")&&(Eq(model,"col1")||Eq(model,"col2"))){
        const auto stem=Eq(model,"col1")?"col1":"col2";Re3AppearancePlan p{};p.size=sizeof(p);
        p.model=Archive(std::string(stem)+".dff",false,"modloader/valkyrie-base/world/models/campaign");
        p.model_textures=Archive(std::string(stem)+".txd",false,"modloader/valkyrie-base/world/models/campaign");
        if(!Present(host,p.model)||!Present(host,p.model_textures)){p.model=Archive(std::string(stem)+".dff",false);p.model_textures=Archive(std::string(stem)+".txd");}
        if(!Present(host,p.model)||!Present(host,p.model_textures))return 0;
        *out=p;return 1;
    }
    if(!Eq(scene,"BET")||!((operation==RE3_APPEARANCE_ACCOMPLICE&&(Eq(model,"colrob")||Eq(model,"miguel")))||(operation==RE3_APPEARANCE_SCENE_WEAPON&&(Eq(model,"playerx")||Eq(model,"colrob")))))return 0;
    const auto name=operation==RE3_APPEARANCE_ACCOMPLICE?"robber":Eq(model,"colrob")?"colrob":"playerx";
    // COLROB is a cutscene donor, not a selectable-player clump: its root is
    // "colrob", which the player-only validator intentionally rejects.
    const bool playerClump=!Eq(name,"colrob");
    Re3AppearancePlan p{};p.size=sizeof(p);p.model=Archive(std::string(name)+".dff",playerClump,"modloader/valkyrie-base/world/models/campaign");p.model_textures=Archive(std::string(name)+".txd",false,"modloader/valkyrie-base/world/models/campaign");
    if(!Present(host,p.model)||!Present(host,p.model_textures)){p.model=Archive(std::string(name)+".dff",playerClump);p.model_textures=Archive(std::string(name)+".txd");}
    *out=p;return 1;
}catch(...){return 0;}
uint32_t Neck(void*,const Re3AppearanceVertex* vertices,uint32_t vertexCount,const Re3AppearanceTriangle* triangles,uint32_t triangleCount,uint16_t* kept,uint32_t capacity){
    if(!vertices||!triangles||!kept||vertexCount!=169||triangleCount!=212||capacity<190)return 0;
    bool neck[169]{};unsigned neckCount=0;
    for(unsigned i=0;i<169;++i){const auto& p=vertices[i];neck[i]=p.x>.29f&&p.x<.47f&&p.y>.02f&&p.y<.17f&&p.z>-.07f&&p.z<.08f&&p.u>.50f&&p.u<.75f&&p.v>1.38f&&p.v<1.50f;neckCount+=neck[i];}
    if(neckCount!=19)return 0;uint16_t selected[212]{};uint32_t count=0;
    for(unsigned i=0;i<212;++i){const auto& t=triangles[i];if(t.a>=169||t.b>=169||t.c>=169)return 0;const bool any=neck[t.a]||neck[t.b]||neck[t.c],all=neck[t.a]&&neck[t.b]&&neck[t.c];if(any!=all)return 0;if(!all)selected[count++]=uint16_t(i);}
    if(count!=190)return 0;std::copy(selected,selected+count,kept);return count;
}
uint32_t Weapon(void*,const char* name){return Eq(name,"shot_all")||Eq(name,"colt_all")||Eq(name,"m16_all");}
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
