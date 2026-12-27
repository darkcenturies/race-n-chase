#include "common.h"
#include "GripHost.h"
#include "AlphaWeaponHost.h"
#include "CharacterHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "FirstPersonClient.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "RpAnimBlend.h"
#include "VisibilityPlugins.h"
#include "ModelInfo.h"
#include "RwHelper.h"
#include "NodeName.h"
#include "CutsceneMgr.h"
#include "Camera.h"
#include "Ped.h"
#include "Weapon.h"
#include <vector>
#include <cstring>
#include <cmath>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3CharacterService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(characters) || !campaign->characters)return nullptr;
    const auto* api=campaign->characters;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
template<size_t N>void Name(char (&dst)[N],const char* src){if(src){std::strncpy(dst,src,N-1);dst[N-1]=0;}}
Re3CharacterMatrix Copy(const RwMatrix& m){return {{m.right.x,m.right.y,m.right.z},{m.up.x,m.up.y,m.up.z},{m.at.x,m.at.y,m.at.z},{m.pos.x,m.pos.y,m.pos.z}};}
RwMatrix Copy(const Re3CharacterMatrix& m){RwMatrix result;RwMatrixSetIdentity(&result);result.right={m.right.x,m.right.y,m.right.z};result.up={m.up.x,m.up.y,m.up.z};result.at={m.at.x,m.at.y,m.at.z};result.pos={m.position.x,m.position.y,m.position.z};RwMatrixUpdate(&result);return result;}
Re3GripFrame Frame(RpClump* clump,int weapon,uint32_t flags){
    Re3GripFrame result{};result.size=sizeof(result);result.weapon=weapon;result.flags=flags;
    auto* root=RpClumpGetFrame(clump);Name(result.root_name,GetFrameNodeName(root));
    auto* model=reinterpret_cast<CClumpModelInfo*>(CVisibilityPlugins::GetFrameHierarchyId(root));
    if(model)Name(result.model_name,model->GetModelName());
    if(CCutsceneMgr::HasLoaded()){result.flags|=RE3_GRIP_CUTSCENE;Name(result.scene,CCutsceneMgr::GetCutsceneName());}
    return result;
}
bool Finite(const Re3CharacterPose& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::isfinite(p.w);}
bool Finite(const Re3CharacterMatrix& m){for(auto v:{m.right,m.up,m.at,m.position})if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))return false;return true;}
void Grips(RpClump* clump,uint32_t mode,int weapon,uint32_t flags) try {
    const auto* api=Service();if(!api || !clump || !IsClumpSkinned(clump))return;
    auto* data=*RPANIMBLENDCLUMPDATA(clump);if(!data || data->numFrames<=0 || data->numFrames>1024)return;
    auto* hierarchy=GetAnimHierarchyFromSkinClump(clump);
    if(mode==RE3_GRIP_SUPPORT && (!hierarchy || hierarchy->numNodes<=0 || hierarchy->numNodes>1024))return;
    std::vector<Re3GripBone> bones(data->numFrames);std::vector<Re3GripAnimation> animations;
    for(int i=0;i<data->numFrames;++i){auto* frame=data->frames[i].hanimFrame;if(!frame)return;
        auto& bone=bones[i];bone.tag=data->frames[i].nodeID;bone.local={frame->q.imag.x,frame->q.imag.y,frame->q.imag.z,frame->q.real,{frame->t.x,frame->t.y,frame->t.z}};
        if(mode==RE3_GRIP_SUPPORT){const auto index=RpHAnimIDGetIndex(hierarchy,bone.tag);if(index<0 || index>=hierarchy->numNodes)return;bone.world=Copy(hierarchy->matrices[index]);}
    }
    for(auto* link=data->link.next;link;link=link->next){
        if(animations.size()>=1024)return;auto* association=CAnimBlendAssociation::FromLink(link);if(!association->hierarchy)continue;
        Re3GripAnimation animation{};Name(animation.name,association->hierarchy->name);animation.blend=association->blendAmount;animation.time=association->currentTime;animations.push_back(animation);
    }
    auto frame=Frame(clump,weapon,flags);
    if(!api->grips(api->user,Re3CharacterResources(),mode,&frame,bones.data(),uint32_t(bones.size()),animations.data(),uint32_t(animations.size())))return;
    for(const auto& bone:bones)if(!Finite(bone.local) || (mode==RE3_GRIP_SUPPORT && !Finite(bone.world)))return;
    for(int i=0;i<data->numFrames;++i){
        if(mode==RE3_GRIP_SUPPORT){const auto index=RpHAnimIDGetIndex(hierarchy,bones[i].tag);hierarchy->matrices[index]=Copy(bones[i].world);}
        else{auto* frame=data->frames[i].hanimFrame;const auto& q=bones[i].local;frame->q.imag={q.x,q.y,q.z};frame->q.real=q.w;}
    }
}catch(const std::exception&){}
}
void Re3CharacterUpdateGrips(RpClump* clump){Grips(clump,RE3_GRIP_ANIMATE,-1,0);}
void Re3CharacterPreviewGrips(RpClump* clump){Grips(clump,RE3_GRIP_PREVIEW,-1,0);}
void Re3CharacterPrepareGrips(RpClump* clump,int weapon,bool vehicle,bool driveby){Grips(clump,RE3_GRIP_PREPARE,weapon,(vehicle?RE3_GRIP_IN_VEHICLE:0)|(driveby?RE3_GRIP_DRIVEBY:0));}
void Re3CharacterFitWeapon(RpClump* clump,int weapon,bool vehicle){Grips(clump,RE3_GRIP_SUPPORT,weapon,vehicle?RE3_GRIP_IN_VEHICLE:0);}
void Re3CharacterFitCutsceneWeapon(RpClump* clump){
    const auto* api=Service();if(!api||!clump||!IsClumpSkinned(clump))return;const auto frame=Frame(clump,-1,0);
    const int weapon=api->scene_weapon(api->user,Re3CharacterResources(),&frame);if(weapon<0)return;
    auto* hierarchy=GetAnimHierarchyFromSkinClump(clump);if(!hierarchy)return;
    RpHAnimHierarchyUpdateMatrices(hierarchy);Re3CharacterFitWeapon(clump,weapon,false);
}
void Re3CharacterWeaponAttachment(RpClump* clump,int weapon,const RwMatrix* hand,RwMatrix* result){
    if (!hand || !result) return;
    *result = *hand;
    const auto* api = Service();
    if (api && clump) {
        const auto frame = Frame(clump, weapon, 0);
        Re3CharacterMatrix offset{};
        if (api->weapon_attachment(api->user, Re3CharacterResources(), &frame, &offset) && Finite(offset)) {
            const auto native = Copy(offset);
            rw::Matrix::mult(result, &native, hand);
        }
    }

    CMatrix grip;
    if (Re3AlphaWeaponHandOffset(weapon, grip)) {
        const auto native = Copy({{grip.rx, grip.ry, grip.rz}, {grip.fx, grip.fy, grip.fz},
                                  {grip.ux, grip.uy, grip.uz}, {grip.px, grip.py, grip.pz}});
        const RwMatrix base = *result;
        rw::Matrix::mult(result, &native, &base);
    }
}
void Re3CharacterWeaponPoint(RpClump* clump,int weapon,CVector& point){
    const auto* api=Service();if(!api||!clump||!IsClumpSkinned(clump))return;
    const auto frame=Frame(clump,weapon,0);Re3CharacterVector copy{point.x,point.y,point.z};
    if(api->weapon_point(api->user,Re3CharacterResources(),&frame,&copy)&&std::isfinite(copy.x)&&std::isfinite(copy.y)&&std::isfinite(copy.z))point={copy.x,copy.y,copy.z};
}
bool Re3CharacterDriveByGrip(CPed* ped){
#ifdef EX_FIRST_PERSON
    if(!re3mod::FirstPerson()||!ped||!ped->IsPlayer()||!ped->bInVehicle||!ped->GetWeapon()||ped->GetWeapon()->m_eWeaponType!=WEAPONTYPE_UZI)return false;
    const auto& camera=TheCamera.Cams[TheCamera.ActiveCam];return camera.Mode==CCam::MODE_REAL_1ST_PERSON&&(camera.LookingLeft||camera.LookingRight);
#else
    return false;
#endif
}
