#include "common.h"
#include "TextureMipmapHost.h"
#include "World.h"
#include "PlayerPed.h"
#include "Projectile.h"
#include "ModelInfo.h"
#include "WeaponInfo.h"
#include "VisibilityPlugins.h"
#include "RpAnimBlend.h"
#include "AnimBlendAssociation.h"
#include "RwHelper.h"
#include "CutsceneMgr.h"
#include "Streaming.h"
#include "ModelIndices.h"
#include "TxdStore.h"
#include "GripHost.h"
#include "DarkelHost.h"
#include "DarkelWeaponHost.h"
#include "DarkelRewardModelHost.h"
#include <filesystem>
#include <cstring>
#include <vector>

namespace {
RpGeometry* geometry[2]{};
RpGeometry* originals[2]{};
RpAtomic* heldJar=nullptr;
int rewardTxd=-1;
bool Ensure(int index)try{
    if(geometry[index])return true;
    const int id=CWeaponInfo::GetWeaponInfo(index?WEAPONTYPE_ROCKETLAUNCHER:WEAPONTYPE_MOLOTOV)->m_nModelId;
    CStreaming::RequestModel(id,0);CStreaming::LoadAllRequestedModels(false);
    auto* info=CModelInfo::GetModelInfo(id);if(!info || !info->GetRwObject())return false;
    auto* atomic=reinterpret_cast<RpAtomic*>(info->GetRwObject());auto* source=RpAtomicGetGeometry(atomic);
    // Derived meshes are authored from the local stock weapons in Blender.
    // Resolve their retained stock texture names in that weapon's dictionary.
    // Only this player's reward instances change; shared stock stays untouched.
    if(!source || source->flags & rw::Geometry::NATIVE || source->numMorphTargets!=1 || !source->triangles || !source->morphTargets[0].vertices)return false;
    const auto* files=Re3DarkelWeaponFiles(uint32_t(index)+1);
    if(!files || files->size<sizeof(*files) || !files->geometry || !files->dictionary)return false;
    const auto path=std::filesystem::u8path(files->geometry);
    RpGeometry* copy=nullptr;
    std::error_code error;
    if(std::filesystem::is_regular_file(path,error)){
        if(rewardTxd<0){
            rewardTxd=CTxdStore::AddTxdSlot("gta2k_dk_rewards");
            if(rewardTxd>=0){
                const auto texturePath=std::filesystem::u8path(files->dictionary);
                auto* texture=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,texturePath.string().c_str());
                auto* dict=texture && RwStreamFindChunk(texture,rwID_TEXDICTIONARY,nullptr,nullptr)?rw::TexDictionary::streamRead(texture):nullptr;
                if(texture)RwStreamClose(texture,nullptr);
                if(dict){
                    CTxdStore::GetSlot(rewardTxd)->texDict=dict;CTxdStore::AddRef(rewardTxd);
                    RwTexDictionaryForAllTextures(dict,[](RwTexture* t,void*)->RwTexture*{t->raster=rw::Raster::convertTexToCurrentPlatform(t->raster);Re3CompleteTextureMips(t);return t;},nullptr);
                }
                else{CTxdStore::RemoveTxdSlot(rewardTxd);rewardTxd=-1;}
            }
        }
        struct CurrentTxd {CurrentTxd(int id){CTxdStore::PushCurrentTxd();CTxdStore::SetCurrentTxd(id);}~CurrentTxd(){CTxdStore::PopCurrentTxd();}} current(rewardTxd>=0?rewardTxd:info->GetTxdSlot());
        RpClump* clump=nullptr;auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,path.string().c_str());
        if(stream){if(RwStreamFindChunk(stream,rwID_CLUMP,nullptr,nullptr))clump=RpClumpStreamRead(stream);RwStreamClose(stream,nullptr);}
        if(clump){
            auto* remade=GetFirstAtomic(clump);if(remade){copy=RpAtomicGetGeometry(remade);if(copy)copy->addRef();}
            RpClumpDestroy(clump);
        }
    }
    // A selected authored variant requires its declared art. Missing payloads
    // fail selection rather than silently changing the shared ordinary model.
    if(!copy)return false;
    if(!index){
        heldJar=RpAtomicClone(atomic);if(!heldJar){copy->destroy();return false;}
        auto* frame=RwFrameCreate();if(!frame){RpAtomicDestroy(heldJar);heldJar=nullptr;copy->destroy();return false;}RpAtomicSetFrame(heldJar,frame);RpAtomicSetGeometry(heldJar,copy,0);RpAtomicSetRenderCallBack(heldJar,nullptr);
    }
    source->addRef();originals[index]=source;geometry[index]=copy;
    return true;
}catch(...){return false;}
RwMatrix* Hand(CPed* ped){
    if(!ped || !ped->m_rwObject || !ped->m_pFrames[PED_HANDR])return nullptr;
    if(IsClumpSkinned(ped->GetClump())){
        auto* hierarchy=GetAnimHierarchyFromSkinClump(ped->GetClump());if(!hierarchy)return nullptr;
        const int index=RpHAnimIDGetIndex(hierarchy,ped->m_pFrames[PED_HANDR]->nodeID);
        return index<0 || index>=hierarchy->numNodes?nullptr:&RpHAnimHierarchyGetMatrixArray(hierarchy)[index];
    }
    auto* frame=ped->m_pFrames[PED_HANDR];return frame && frame->frame?RwFrameGetLTM(frame->frame):nullptr;
}
bool JarAttachment(CPed* ped,RwMatrix& result){
    auto* hand=Hand(ped);if(!hand)return false;
    result=*hand;
    if(IsClumpSkinned(ped->GetClump()))Re3CharacterWeaponAttachment(ped->GetClump(),CWeaponInfo::GetWeaponInfo(WEAPONTYPE_MOLOTOV)->m_nModelId,hand,&result);
    return true;
}
struct Swap {RpGeometry* target;RpGeometry* original;CBaseModelInfo* info;bool restore;bool jar;};
void WeaponAtomic(RpAtomic* atomic,Swap& swap){
    if(!atomic)return;
    if(CVisibilityPlugins::GetAtomicModelInfo(atomic)!=swap.info)return;
    RpAtomicSetFlags(atomic,swap.jar && !swap.restore?0:rpATOMICRENDER);
    if(swap.restore){if((RpAtomicGetGeometry(atomic)==geometry[0] || RpAtomicGetGeometry(atomic)==geometry[1]) && swap.original)RpAtomicSetGeometry(atomic,swap.original,rpGEOMETRYLOCKALL);}
    else if(!swap.jar && RpAtomicGetGeometry(atomic)!=swap.target)RpAtomicSetGeometry(atomic,swap.target,rpGEOMETRYLOCKALL);
}
void Weapon(CPed* ped,bool forceRestore){
    if(!ped || ped!=FindPlayerPed() || !ped->m_rwObject)return;
    for(int index=0;index<2;++index){
    const int id=CWeaponInfo::GetWeaponInfo(index?WEAPONTYPE_ROCKETLAUNCHER:WEAPONTYPE_MOLOTOV)->m_nModelId;
    auto* info=CModelInfo::GetModelInfo(id);if(!info || !info->GetRwObject())continue;
    const bool custom=!forceRestore && Re3DarkelSelectedWeapon()==(index?RE3_DW_LAUNCHER:RE3_DW_JAR);
    if(custom && !Ensure(index))continue;
    if(!custom && !geometry[index])continue;
    Swap swap{geometry[index],RpAtomicGetGeometry(reinterpret_cast<RpAtomic*>(info->GetRwObject())),info,!custom,index==0};
    if(IsClumpSkinned(ped->GetClump())){
        if(ped->m_wepModelID==id || !custom)WeaponAtomic(ped->m_pWeaponModel,swap);
    }else if(ped->m_pFrames[PED_HANDR] && ped->m_pFrames[PED_HANDR]->frame){
        RwFrameForAllObjects(ped->m_pFrames[PED_HANDR]->frame,[](RwObject* object,void* data)->RwObject*{WeaponAtomic(reinterpret_cast<RpAtomic*>(object),*static_cast<Swap*>(data));return object;},&swap);
    }
    }
}
}
bool Re3DarkelJarModelReady(){return Ensure(0);}
bool Re3DarkelRewardModelReady(int index){return index>=0 && index<2 && Ensure(index);}
void Re3DarkelRewardEntityModel(CEntity* entity,int index){if(index>=0 && index<2 && entity && entity->GetAtomic() && Ensure(index))RpAtomicSetGeometry(entity->GetAtomic(),geometry[index],rpGEOMETRYLOCKALL);}
bool Re3DarkelJarProjectileModel(CProjectile* projectile){
    if(!projectile || !projectile->m_rwObject || !projectile->GetAtomic() || !Ensure(0))return false;
    RpAtomicSetGeometry(projectile->GetAtomic(),geometry[0],rpGEOMETRYLOCKALL);return true;
}
bool Re3DarkelJarHandPosition(CPed* ped,CVector& position){
    RwMatrix attachment;if(!JarAttachment(ped,attachment))return false;
    const auto* files=Re3DarkelWeaponFiles(RE3_DW_JAR);if(!files || files->size<sizeof(*files))return false;
    position=CVector(attachment.pos)+CVector(attachment.right)*files->release_offset[0]+CVector(attachment.up)*files->release_offset[1]+CVector(attachment.at)*files->release_offset[2];
    return true;
}
void Re3DarkelWeaponModel(CPed* ped){Weapon(ped,false);}
RpAtomic* Re3DarkelJarHandAtomic(CPed* ped){
    if(ped!=FindPlayerPed() || !Re3CampaignDarkel() || !Re3DarkelJarInHand() || ped->bInVehicle || ped->DyingOrDead() || (Re3DarkelSelectedWeapon()!=RE3_DW_JAR && ped->GetWeapon()->m_eWeaponType!=WEAPONTYPE_UNARMED) || CCutsceneMgr::IsCutsceneProcessing() || !Ensure(0))return nullptr;
    auto* hand=Hand(ped);if(!hand)return nullptr;
    auto* frame=RpAtomicGetFrame(heldJar);if(!frame)return nullptr;auto* matrix=RwFrameGetMatrix(frame);
    if(!JarAttachment(ped,*matrix))return nullptr;
    // Use the Molotov's actual hand-local attachment, including skin rig grip
    // corrections. A forced world-upright jar slid against the wrist/lid.
    RwMatrixUpdate(matrix);RwFrameUpdateObjects(frame);return heldJar;
}
void Re3DarkelJarHandRender(CPed* ped){
    if (auto* atomic = Re3DarkelJarHandAtomic(ped)) RpAtomicRender(atomic);
}
void Re3DarkelRewardModelsReset(){
    Weapon(FindPlayerPed(),true);
    if(heldJar){auto* frame=RpAtomicGetFrame(heldJar);RpAtomicDestroy(heldJar);if(frame)RwFrameDestroy(frame);heldJar=nullptr;}
    for(int i=0;i<2;++i){
        if(geometry[i])geometry[i]->destroy();if(originals[i])originals[i]->destroy();geometry[i]=originals[i]=nullptr;
    }
    if(rewardTxd>=0){CTxdStore::RemoveTxdSlot(rewardTxd);rewardTxd=-1;}
}
