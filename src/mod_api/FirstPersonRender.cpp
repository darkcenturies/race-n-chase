#include "FirstPersonRender.h"
#include "FirstPersonClient.h"
#include "Ped.h"
#include "Camera.h"
#include "main.h"
#include "RpAnimBlend.h"
#include "Bones.h"
#include "Vehicle.h"
#include "AnimBlendAssociation.h"
#include "VisibilityPlugins.h"
#include "Weapon.h"
#include "WeaponInfo.h"
#include <algorithm>
namespace {
bool DriveByView(CPed* ped){
    if(!re3mod::FirstPersonDriveBy() || !ped || !ped->IsPlayer() || !ped->Driving() ||
       !ped->m_pMyVehicle || ped->m_pMyVehicle->pDriver!=ped || !ped->GetClump() ||
       ped->m_wepModelID<0 || ped->GetWeapon()->m_eWeaponType!=WEAPONTYPE_UZI)return false;
    const auto& cam=TheCamera.Cams[TheCamera.ActiveCam];
    return cam.Mode==CCam::MODE_REAL_1ST_PERSON && (cam.LookingLeft || cam.LookingRight);
}
RwMatrix ArmTurn(const RwMatrix& original,const float q[4],RwV3d position){
    RwMatrix rotation,result;RwMatrixSetIdentity(&rotation);
    CQuaternion(q[0],q[1],q[2],q[3]).Get(&rotation);RwMatrixUpdate(&rotation);
    rw::Matrix::mult(&result,&original,&rotation);result.pos=position;RwMatrixUpdate(&result);return result;
}
}
Re3FirstPersonArmScope::Re3FirstPersonArmScope(CPed* ped){
    if(!DriveByView(ped))return;
    const auto* api=re3mod::FirstPersonDriveBy();
    const bool right=TheCamera.Cams[TheCamera.ActiveCam].LookingRight;
    auto* clump=ped->GetClump();
    const auto id=right?ANIM_STD_CAR_DRIVEBY_RIGHT:ANIM_STD_CAR_DRIVEBY_LEFT;
    const auto* association=RpAnimBlendClumpGetAssociation(clump,id);
    if(!association || association->blendAmount<=.01f)return;
    const int tags[3]={BONE_upperarmr,BONE_lowerarmr,BONE_Rhand};int indices[3]{};
    RwMatrix old[3],posed[3];
    hierarchy=IsClumpSkinned(clump)?GetAnimHierarchyFromSkinClump(clump):nullptr;
    for(int i=0;i<3;++i){
        if(hierarchy){
            indices[i]=RpHAnimIDGetIndex(hierarchy,tags[i]);
            if(indices[i]<0 || indices[i]>=hierarchy->numNodes)return;
            old[i]=hierarchy->matrices[indices[i]];
        }else{
            auto* node=RpAnimBlendClumpFindFrame(clump,ConvertBoneTag2BoneName(tags[i]));
            if(!node || !node->frame || !RwFrameGetParent(node->frame))return;
            frames[i]=node->frame;local[i]=*RwFrameGetMatrix(frames[i]);old[i]=*RwFrameGetLTM(frames[i]);
        }
    }
    const auto side=ped->m_pMyVehicle->GetRight();
    const Re3FpArmInput input{sizeof(input),right?1u:0u,
        {old[0].pos.x,old[0].pos.y,old[0].pos.z},{old[1].pos.x,old[1].pos.y,old[1].pos.z},
        {old[2].pos.x,old[2].pos.y,old[2].pos.z},{side.x,side.y,side.z},association->blendAmount};
    Re3FpArmPose result{};if(!api->drive_by_arm(api->user,&input,&result))return;
    posed[0]=ArmTurn(old[0],result.upper_rotation,old[0].pos);
    posed[1]=ArmTurn(old[1],result.lower_rotation,{result.elbow.x,result.elbow.y,result.elbow.z});
    RwMatrix inverse,relative;RwMatrixInvert(&inverse,&old[1]);rw::Matrix::mult(&relative,&old[2],&inverse);
    rw::Matrix::mult(&posed[2],&relative,&posed[1]);posed[2].pos={result.wrist.x,result.wrist.y,result.wrist.z};RwMatrixUpdate(&posed[2]);
    if(hierarchy){
        const int count=hierarchy->numNodes;
        std::vector<int> parents(count,-1),stack(1,-1);int parent=-1;
        for(int i=0;i<count;++i){
            parents[i]=parent;const auto flags=hierarchy->nodeInfo[i].flags;
            if(flags & rpHANIMPUSHPARENTMATRIX)stack.push_back(parent);
            if(flags & rpHANIMPOPPARENTMATRIX){if(stack.empty())return;parent=stack.back();stack.pop_back();}else parent=i;
        }
        saved.assign(hierarchy->matrices,hierarchy->matrices+count);
        for(int i=0;i<count;++i){
            int arm=-1;
            for(int ancestor=i;ancestor>=0 && arm<0;ancestor=parents[ancestor])
                for(int j=0;j<3;++j)if(ancestor==indices[j]){arm=j;break;}
            if(arm<0)continue;
            RwMatrix inv,child;RwMatrixInvert(&inv,&old[arm]);
            rw::Matrix::mult(&child,&saved[i],&inv);rw::Matrix::mult(&hierarchy->matrices[i],&child,&posed[arm]);
        }
    }else{
        for(int i=0;i<3;++i){
            RwMatrix inv;RwMatrixInvert(&inv,RwFrameGetLTM(RwFrameGetParent(frames[i])));
            rw::Matrix::mult(RwFrameGetMatrix(frames[i]),&posed[i],&inv);
            RwMatrixUpdate(RwFrameGetMatrix(frames[i]));RwFrameUpdateObjects(frames[i]);
        }
    }
    active=true;
}
Re3FirstPersonArmScope::~Re3FirstPersonArmScope(){
    if(!active)return;
    if(hierarchy)std::copy(saved.begin(),saved.end(),hierarchy->matrices);
    else for(int i=0;i<3;++i){*RwFrameGetMatrix(frames[i])=local[i];RwFrameUpdateObjects(frames[i]);}
}
void Re3FirstPersonDriveByCamera(CVehicle* car,bool right,CVector& source,const CVector& front){
    const auto* api=re3mod::FirstPersonDriveBy();if(!api || !car || !car->pDriver || !car->pDriver->IsPlayer())return;
    const float side=DotProduct(source-car->GetPosition(),car->GetRight());
    const float extent=car->GetColModel()->boundingBox.max.x+.04f;
    Re3FpVector offset{};api->drive_by_camera(api->user,car->GetModelIndex(),right?1u:0u,right?extent-side:extent+side,&offset);
    source+=car->GetRight()*offset.x+car->GetForward()*offset.y+car->GetUp()*offset.z;
}
bool Re3FirstPersonDriveByMuzzle(CPed* ped,const CVector& offset,CVector& muzzle){
    if(!DriveByView(ped))return false;
    Re3FirstPersonArmScope pose(ped);
    auto* clump=ped->GetClump();const RwMatrix* matrix=nullptr;
    if(IsClumpSkinned(clump)){
        auto* hierarchy=GetAnimHierarchyFromSkinClump(clump);if(!hierarchy)return false;
        const int index=RpHAnimIDGetIndex(hierarchy,BONE_Rhand);if(index<0 || index>=hierarchy->numNodes)return false;
        matrix=&hierarchy->matrices[index];
    }else{
        RpAtomic* weapon=nullptr;
        RpClumpForAllAtomics(clump,[](RpAtomic* a,void* raw)->RpAtomic*{
            if(CVisibilityPlugins::GetAtomicModelInfo(a))*static_cast<RpAtomic**>(raw)=a;return a;
        },&weapon);
        if(!weapon || !RpAtomicGetFrame(weapon))return false;
        matrix=RwFrameGetLTM(RpAtomicGetFrame(weapon));
    }
    RwV3dTransformPoints(&muzzle,&offset,1,matrix);return true;
}
#ifdef EX_PHOTO_MODE
#include "PhotoMode.h"
#endif
Re3FirstPersonHeadScope::Re3FirstPersonHeadScope(CPed* ped){
    const auto* api=re3mod::FirstPerson();if(!api || !ped || !ped->GetClump())return;
    uint32_t flags=ped->IsPlayer()?RE3_FP_PLAYER:0;
    if(RwCameraGetCurrentCamera()==Scene.camera)flags|=RE3_FP_MAIN_CAMERA;
    const auto& camera=TheCamera.Cams[TheCamera.ActiveCam];
    if(camera.Mode==CCam::MODE_REAL_1ST_PERSON)flags|=RE3_FP_VIEW;
    if(camera.LookingBehind)flags|=RE3_FP_LOOK_BEHIND;
#ifdef EX_PHOTO_MODE
    if(CPhotoMode::IsPhotoModeEnabled())flags|=RE3_FP_PHOTO;
#endif
    if(!api->hide_head(api->user,flags))return;
#ifdef PED_SKIN
    if(IsClumpSkinned(ped->GetClump())){
        if(auto* hierarchy=GetAnimHierarchyFromSkinClump(ped->GetClump())){
            const auto index=RpHAnimIDGetIndex(hierarchy,ConvertPedNode2BoneTag(PED_HEAD));
            if(index>=0 && index<hierarchy->numNodes){
                auto* matrices=RpHAnimHierarchyGetMatrixArray(hierarchy);
                std::vector<int> parents(hierarchy->numNodes,-1),stack(1,-1);int parent=-1;
                for(int i=0;i<hierarchy->numNodes;++i){
                    parents[i]=parent;const auto flags=hierarchy->nodeInfo[i].flags;
                    if(flags & rpHANIMPUSHPARENTMATRIX)stack.push_back(parent);
                    if(flags & rpHANIMPOPPARENTMATRIX){if(stack.empty())return;parent=stack.back();stack.pop_back();}else parent=i;
                }
                matrix=&matrices[index];
                for(int i=0;i<hierarchy->numNodes;++i){
                    int ancestor=parents[i];while(ancestor>=0 && ancestor!=index)ancestor=parents[ancestor];
                    if(ancestor==index){children.push_back({&matrices[i],matrices[i]});const RwV3d zero{0,0,0};RwMatrixScale(&matrices[i],&zero,rwCOMBINEPRECONCAT);}
                }
            }
        }
    }else
#endif
    if(ped->m_pFrames[PED_HEAD] && ped->m_pFrames[PED_HEAD]->frame){
        frame=ped->m_pFrames[PED_HEAD]->frame;matrix=RwFrameGetMatrix(frame);
    }
    if(!matrix)return;
    saved=*matrix;const RwV3d zero{0,0,0};RwMatrixScale(matrix,&zero,rwCOMBINEPRECONCAT);
    if(frame)RwFrameUpdateObjects(frame);
}
Re3FirstPersonHeadScope::~Re3FirstPersonHeadScope(){if(matrix){*matrix=saved;if(frame)RwFrameUpdateObjects(frame);}for(const auto& child:children)*child.matrix=child.saved;}
Re3FirstPersonMaterialScope::Re3FirstPersonMaterialScope(CEntity* entity, bool mainViewPublication){
    const auto* api=re3mod::FirstPerson();if(!api || !entity || !entity->IsVehicle())return;
    auto* vehicle=static_cast<CVehicle*>(entity);
    if(!vehicle->pDriver || !vehicle->pDriver->IsPlayer() || !vehicle->GetClump())return;
    uint32_t flags=RE3_FP_PLAYER;
    if(mainViewPublication || RwCameraGetCurrentCamera()==Scene.camera)flags|=RE3_FP_MAIN_CAMERA;
    if(TheCamera.Cams[TheCamera.ActiveCam].Mode==CCam::MODE_REAL_1ST_PERSON)flags|=RE3_FP_VIEW;
#ifdef EX_PHOTO_MODE
    if(CPhotoMode::IsPhotoModeEnabled())flags|=RE3_FP_PHOTO;
#endif
    struct Context{Re3FirstPersonMaterialScope* self;const Re3FirstPersonService* api;uint32_t model,flags;} context{this,api,uint32_t(vehicle->GetModelIndex()),flags};
    static_assert(MI_COACH==127,"The module policy's native model ID changed");
    RpClumpForAllAtomics(vehicle->GetClump(),[](RpAtomic* atomic,void* raw)->RpAtomic*{
        const auto& context=*static_cast<Context*>(raw);auto* geometry=RpAtomicGetGeometry(atomic);if(!geometry)return atomic;
        for(int i=0;i<geometry->matList.numMaterials;++i){
            auto* material=geometry->matList.materials[i];if(!material)continue;
            auto colour=*RpMaterialGetColor(material);const uint8_t rgba[]={colour.red,colour.green,colour.blue,colour.alpha};uint8_t alpha=colour.alpha;
            if(!context.api->material_alpha(context.api->user,context.model,context.flags,RpMaterialGetTexture(material)?1u:0u,rgba,&alpha))continue;
            auto& saved=context.self->saved;
            if(std::none_of(saved.begin(),saved.end(),[&](const Saved& item){return item.material==material;})){
                saved.push_back({material,colour.alpha});colour.alpha=alpha;RpMaterialSetColor(material,&colour);
            }
        }
        return atomic;
    },&context);
}
Re3FirstPersonMaterialScope::~Re3FirstPersonMaterialScope(){
    for(const auto& item:saved){auto colour=*RpMaterialGetColor(item.material);colour.alpha=item.alpha;RpMaterialSetColor(item.material,&colour);}
}
