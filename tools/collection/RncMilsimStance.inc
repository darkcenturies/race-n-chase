// Included by PlayerPed.cpp. The standard duck state rejects both gun aim
// and attacks, so use the existing lower-body tracks as a separate layer.
#include "RncMilsimAnimations.h"
#include "RncMilsim.h"
#include "Bones.h"

bool RncMilsimCrouched()
{
    if (!RncMilsimEnabled()) return false;
    auto *pad = CPad::GetPad(0);
    if (!pad || !pad->GetChar('C') || pad->ArePlayerControlsDisabled()) return false;
    auto *player = FindPlayerPed();
    if (!player || player->InVehicle() || !player->bIsStanding ||
        CReplay::IsPlayingBack() || CCutsceneMgr::IsRunning()) return false;
    switch (player->m_nPedState) {
    case PED_NONE: case PED_IDLE: case PED_AIM_GUN: case PED_ATTACK: case PED_SNIPER_MODE:
        return true;
    default:
        return false;
    }
}

static void RncMilsimStance(CPlayerPed *ped)
{
    if (!RncMilsimEnabled() || !ped->m_rwObject || ped != FindPlayerPed()) return;
    auto *clump = ped->GetClump();
    const bool low = RncMilsimCrouched();
    auto *pose = RpAnimBlendClumpGetAssociation(clump, ANIM_STD_DUCK_LOW);
    if (!low && !pose && ped->GetWeapon()->m_eWeaponType != WEAPONTYPE_AK47 &&
        ped->GetWeapon()->m_eWeaponType != WEAPONTYPE_M16 &&
        ped->GetWeapon()->m_eWeaponType != WEAPONTYPE_SHOTGUN) return;

    // Edit only this player's copied association, never the source clip.
    auto mask = [](CAnimBlendAssociation *clip, bool keepLegs) {
        if (!clip) return;
        for (int i = 0; i < clip->numNodes; ++i) {
            auto &track = clip->nodes[i].sequence;
            if (!track) continue;
            bool leg = false;
            for (int tag = BONE_waist; tag <= BONE_footl; ++tag) {
                if (!CGeneral::faststricmp(track->name, ConvertBoneTag2BoneName(tag))) {
                    leg = true;
                    break;
                }
            }
            if (leg != keepLegs) track = nullptr;
        }
    };
    // These two original firing clips also key the legs. Let walking and
    // crouch own those channels while the chest and arms play the shot.
    auto *info = ped->GetWeapon()->GetInfo();
    if (info->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT &&
        (info->m_AnimToPlay == ANIM_STD_WEAPON_AK_BODY || info->m_AnimToPlay == ANIM_STD_WEAPON_PUMP)) {
        auto *fire = RpAnimBlendClumpGetAssociation(clump, info->m_AnimToPlay);
        if (fire && fire->numNodes && fire->nodes[0].sequence) mask(fire, false);
    }
    if (!low) {
        if (pose) pose->blendDelta = -6.0f;
        return;
    }
    if (!pose) {
        pose = CAnimManager::AddAnimation(clump, ASSOCGRP_STD, ANIM_STD_DUCK_LOW);
        mask(pose, true);
        pose->blendAmount = 0.0f;
    }
    const float weight = ped->m_fMoveSpeed > .1f ? .70f : 1.0f;
    pose->blendDelta = (weight - pose->blendAmount) * 10.0f;
}

// Both automatic and tactical reloads share the same deadline. Cancel stale
// progress on interrupted clips, and never award a refill when starting one.
void RncMilsimReload(CWeapon *weapon, CAnimBlendAssociation *clip)
{
    if (!RncMilsimEnabled() || !clip || !clip->hierarchy ||
        (clip->animId != ANIM_STD_AK_RELOAD && clip->animId != ANIM_STD_HGUN_RELOAD))
        return;
    const uint32 now = CTimer::GetTimeInMilliseconds();
    const float seconds = clip->hierarchy->totalLength;
    if (seconds <= 0.0f) return;
    const uint32 duration = Max(weapon->m_nTimer - now, uint32(seconds * 1000.0f + 0.5f));
    if (!duration) return;
    weapon->m_nTimer = now + duration;
    clip->Start(0.0f);
    clip->speed = seconds * 1000.0f / float(duration);
}
