#include "common.h"
#include "FirstPersonHost.h"
#include "FirstPersonClient.h"
#include "Ped.h"
#include "PedIK.h"
#include "RpAnimBlend.h"
#include "FirstPersonProfileMath.h"
#include "World.h"
#include "PlayerPed.h"
#include "Vehicle.h"
#include "Frontend.h"
#include <cstring>

// Engine-owned bone access stays here. Effect state and camera math live in .val.
void Re3FirstPersonCinematic(CPed* ped,bool active,CVector& front,CVector& up,float seconds){
    const auto* api=re3mod::FirstPerson();
    if(!api)return;
    if(!ped || !ped->GetClump() || !ped->m_pFrames[PED_HEAD]){
        api->cinematic(api->user,0,0,nullptr,nullptr,nullptr,seconds);return;
    }
    RwMatrix world{};RwMatrix* head=nullptr;
#ifdef PED_SKIN
    if(IsClumpSkinned(ped->GetClump())){
        auto* hierarchy=GetAnimHierarchyFromSkinClump(ped->GetClump());
        if(hierarchy){
            const int index=RpHAnimIDGetIndex(hierarchy,ped->m_pFrames[PED_HEAD]->nodeID);
            if(index>=0 && index<hierarchy->numNodes)head=&RpHAnimHierarchyGetMatrixArray(hierarchy)[index];
        }
    }else
#endif
    if(ped->m_pFrames[PED_HEAD]->frame)head=CPedIK::GetWorldMatrix(ped->m_pFrames[PED_HEAD]->frame,&world);
    if(!head){api->cinematic(api->user,0,0,nullptr,nullptr,nullptr,seconds);return;}
    const Re3FpBasis basis{{head->right.x,head->right.y,head->right.z},
        {head->up.x,head->up.y,head->up.z},{head->at.x,head->at.y,head->at.z}};
    Re3FpVector f{front.x,front.y,front.z},u{up.x,up.y,up.z};
    if(api->cinematic(api->user,reinterpret_cast<uintptr_t>(ped),active?1u:0u,&basis,&f,&u,seconds)){
        front=CVector(f.x,f.y,f.z);up=CVector(u.x,u.y,u.z);
    }
}
void Re3FirstPersonSideRecoil(CVector& front,CVector& up){
    const auto* api=re3mod::FirstPerson();if(!api)return;
    Re3FpVector f{front.x,front.y,front.z},u{up.x,up.y,up.z};api->side_recoil(api->user,&f,&u);
    front={f.x,f.y,f.z};up={u.x,u.y,u.z};
}
signed char Re3FirstPersonRecoilEnabled=0,Re3FirstPersonCinematicEnabled=0;
float Re3FirstPersonOffsetX=0,Re3FirstPersonOffsetY=0,Re3FirstPersonOffsetZ=0;
void Re3FirstPersonMenuSync(){
#if defined(EX_FIRST_PERSON) && defined(CUSTOM_FRONTEND_OPTIONS)
    const auto* api=re3mod::FirstPerson();
    static bool prepared=false;
    if(!prepared){
        // Module selection is fixed until restart. Remove its added rows when absent.
        if(!api){
            auto& rows=aScreens[MENUPAGE_FIRST_PERSON].m_aEntries;unsigned out=0;
            for(auto& row:rows){
                if(!std::strncmp(row.m_EntryName,"FM_FP",5)){
                    if(row.m_Action==MENUACTION_CFO_SELECT)delete row.m_CFOSelect;
                    else if(row.m_Action==MENUACTION_CFO_SLIDER)delete row.m_CFOSlider;
                }else rows[out++]=row;
            }
            while(out<NUM_MENUROWS)rows[out++]={};
        }
        prepared=true;
    }
    if(!api)return;
    auto* ped=FindPlayerPed();
    if(ped){CVector unused{};Re3FirstPersonOffset(ped,FindPlayerVehicle(),unused);}
    Re3FpPreferences prefs{};prefs.size=sizeof(prefs);api->preferences(api->user,&prefs);
    Re3FirstPersonRecoilEnabled=static_cast<signed char>(prefs.recoil);Re3FirstPersonCinematicEnabled=static_cast<signed char>(prefs.cinematic);
    Re3FirstPersonOffsetX=prefs.offset.x;Re3FirstPersonOffsetY=prefs.offset.y;Re3FirstPersonOffsetZ=prefs.offset.z;
#endif
}
void Re3FirstPersonMenuChanged(signed char,signed char){
    const auto* api=re3mod::FirstPerson();if(!api)return;
    const Re3FpPreferences prefs{sizeof(prefs),Re3FirstPersonRecoilEnabled?1u:0u,Re3FirstPersonCinematicEnabled?1u:0u,
        {Re3FirstPersonOffsetX,Re3FirstPersonOffsetY,Re3FirstPersonOffsetZ}};
    api->set_preferences(api->user,&prefs);
}
void Re3FirstPersonOffsetChanged(float,float){Re3FirstPersonMenuChanged(0,0);Re3FirstPersonMenuSync();}
void Re3FirstPersonOffset(CPed* ped,CVehicle* vehicle,CVector& source){
    const auto* api=re3mod::FirstPerson();if(!api || !ped)return;
    const auto& skin=CWorld::Players[CWorld::PlayerInFocus].m_aSkinName;
    const auto hash=gta2k::firstperson::SkinHash(skin,sizeof(skin));
    Re3FpVector offset{};
    api->offset(api->user,vehicle?vehicle->GetModelIndex():ped->GetModelIndex(),hash,vehicle?1u:0u,&offset);
    const auto& basis=vehicle?vehicle->GetMatrix():ped->GetMatrix();
    source+=basis.GetRight()*offset.x+basis.GetForward()*offset.y+basis.GetUp()*offset.z;
}
