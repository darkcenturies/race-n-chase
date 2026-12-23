#include "PreviewModule.h"
#include "CharacterMath.h"
#include "../source/PreviewIdle.h"
#include "../source/PlayerSetupLayout.h"
#include "../source/MenuExtrasLogic.h"
#include "../ExtendedBindPose.h"
#include <fstream>
namespace {std::filesystem::path root;CampaignAppearanceResolve resolve=nullptr;void* resolver=nullptr;std::vector<gta2k_preview::Track> tracks;bool loaded=false;}
void CampaignPreviewStart(const std::filesystem::path& directory,CampaignAppearanceResolve lookup,void* user){root=directory;resolve=lookup;resolver=user;tracks.clear();loaded=false;}
uint32_t CampaignPreviewAnimation(void*,const Re3PreviewAnimationHost* host) try {
    if(!host||host->size<sizeof(*host)||!host->begin||!host->track)return 0;
    if(!loaded){
        auto path=(root/"anim/ped.ifp").string();if(resolve){const auto* selected=resolve(resolver,path.c_str());if(selected)path=selected;}
        std::ifstream file(path,std::ios::binary|std::ios::ate);if(!file)return 0;
        const auto size=file.tellg();if(size<=0||size>16*1024*1024)return 0;
        std::vector<uint8_t> bytes(static_cast<size_t>(size));file.seekg(0);file.read(reinterpret_cast<char*>(bytes.data()),bytes.size());if(!file)return 0;
        tracks=gta2k_preview::ReadIdle(bytes);loaded=true;
    }
    if(!host->begin(host->user,uint32_t(tracks.size())))return 0;
    for(uint32_t i=0;i<tracks.size();++i){std::vector<Re3PreviewKey> keys;keys.reserve(tracks[i].keys.size());
        for(const auto& k:tracks[i].keys)keys.push_back({k.rotation[0],k.rotation[1],k.rotation[2],k.rotation[3],k.time});
        if(!host->track(host->user,i,tracks[i].name.c_str(),keys.data(),uint32_t(keys.size())))return 0;
    }return 1;
}catch(...){return 0;}
float CampaignPreviewStep(void*,float time,float seconds,float duration){
    if(!std::isfinite(time)||!std::isfinite(duration)||duration<=0)return 0;
    return std::isfinite(seconds)&&seconds>0?std::fmod(time+std::min(seconds,.1f),duration):time;
}
uint32_t CampaignPreviewPlace(void*,const Re3PreviewView* input,Re3CharacterVector* result){
    if(!input||input->size<sizeof(*input)||!result||!std::isfinite(input->width)||!std::isfinite(input->height)||input->width<=0||input->height<=0||!std::isfinite(input->window_x)||!std::isfinite(input->window_y)||input->window_x<=0||input->window_y<=0||input->content_width<=0)return 0;
    gta2k::FrontendViewport view{input->width,input->height,0};view.originX=input->origin_x;view.contentWidth=input->content_width;
    const auto p=gta2k::PlacePlayerPreview(view,input->window_x,input->window_y,{input->bounds.low,input->bounds.high,input->bounds.radius});
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return 0;
    const float zoom=gta2k::PreviewZoom(input->zoom>0?input->zoom:1.f,1.f);
    *result={p.x/zoom,(p.y+1.f)/zoom-1.f,p.z/zoom};return 1;
}
uint32_t CampaignPreviewHead(void*,const Re3CharacterMatrix* parent,const Re3CharacterMatrix* target,Re3CharacterMatrix* result,Re3CharacterPose* pose){
    if(!parent||!target||!result||!pose||!gta2k::rig::Finite(*parent)||!gta2k::rig::Finite(*target))return 0;
    const auto local=gta2k::rig::Mul(*target,gta2k::rig::Inverse(*parent));if(!gta2k::rig::Finite(local))return 0;
    const float a[3][3]={{local.right.x,local.up.x,local.at.x},{local.right.y,local.up.y,local.at.y},{local.right.z,local.up.z,local.at.z}};
    const auto q=extended::BindQuaternion(a);*result=local;*pose={q[0],q[1],q[2],q[3],local.position};return 1;
}
