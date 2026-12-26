#include "MilsimHandling.h"
#include "RncMilsimAnimations.h"
#include "RncMilsimCamera.h"
#include "Streaming.h"
#include "Darkel.h"

namespace {
RncHandling::Magazines spares[WEAPONTYPE_TOTALWEAPONS];
RncHandling::Mode fireModes[WEAPONTYPE_TOTALWEAPONS];
RncHandling::Recoil kick;
RncHandling::Trigger trigger;
int selected = -1;

bool Selectable(int type)
{
    return type == WEAPONTYPE_AK47 || type == WEAPONTYPE_M16 ||
           type == WEAPONTYPE_UZI || type == WEAPONTYPE_SILENCEDUZI;
}

RncHandling::Mode ModeFor(int type)
{
    if (Selectable(type)) return fireModes[type];
    return type == WEAPONTYPE_COLT45 || type == WEAPONTYPE_MAGNUM ||
        type == WEAPONTYPE_SILENCEDPISTOL ? RncHandling::Single : RncHandling::Automatic;
}

void MilsimShot(int type)
{
    if (type == selected) ++trigger.fired;
    const auto mode = TheCamera.Cams[TheCamera.ActiveCam].Mode;
    if (mode != CCam::MODE_REAL_1ST_PERSON && mode != CCam::MODE_SNIPER &&
        mode != CCam::MODE_M16_1STPERSON) return;
    float amount, recovery;
    switch (type) {
    case WEAPONTYPE_COLT45: case WEAPONTYPE_SILENCEDPISTOL: amount=.032f; recovery=10; break;
    case WEAPONTYPE_MAGNUM: amount=.058f; recovery=7; break;
    case WEAPONTYPE_UZI: case WEAPONTYPE_SILENCEDUZI: amount=.016f; recovery=10; break;
    case WEAPONTYPE_SHOTGUN: amount=.081f; recovery=6; break;
    case WEAPONTYPE_AK47: amount=.031f; recovery=6; break;
    case WEAPONTYPE_M16: amount=.021f; recovery=8; break;
    case WEAPONTYPE_SNIPERRIFLE: amount=.048f; recovery=5; break;
    case WEAPONTYPE_MINIGUN: amount=.009f; recovery=8; break;
    default: return;
    }
    kick.shot(amount * (RncMilsimCrouched() ? .72f : 1.f) * (1.f - .18f*RncMilsimAimBlend()), recovery);
}

bool MilsimExchange(CWeapon &gun)
{
    auto *player = FindPlayerPed();
    if (!player || !RncMilsimMagazine(gun.m_eWeaponType) ||
        &player->m_weapons[gun.m_eWeaponType] != &gun || CDarkel::FrenzyOnGoing()) return false;
    int size = gun.GetInfo()->m_nAmountofAmmunition;
    if (size <= 1 || size > 128) return false;
    gun.m_nAmmoInClip = spares[gun.m_eWeaponType].exchange(gun.m_nAmmoInClip, gun.m_nAmmoTotal, size);
    return true;
}
}

void RncMilsimResetAim() { kick = {}; }
void RncMilsimReset()
{
    RncMilsimResetAim();
    for (auto &mag : spares) mag = {};
    for (auto &mode : fireModes) mode = RncHandling::Automatic;
    trigger.release();
    selected = -1;
}

float RncMilsimLift() { return kick.pitch; }
void RncMilsimStep(float &pitch, float &yaw, float dt) { kick.step(pitch, yaw, dt); }
bool RncMilsimMagazine(int type)
{
    return Selectable(type) || type == WEAPONTYPE_COLT45 || type == WEAPONTYPE_SILENCEDPISTOL ||
           type == WEAPONTYPE_MAGNUM || type == WEAPONTYPE_SNIPERRIFLE;
}
const char *RncMilsimMode(int type)
{
    if (!Selectable(type)) return "";
    return fireModes[type] == RncHandling::Single ? "S" : fireModes[type] == RncHandling::Burst ? "3" : "A";
}

bool RncMilsimCanFire() { return trigger.permits(ModeFor(selected)); }

void RncMilsimLoadout(CPlayerPed &player)
{
    const eWeaponType guns[] = { WEAPONTYPE_COLT45, WEAPONTYPE_UZI, WEAPONTYPE_SHOTGUN,
        WEAPONTYPE_AK47, WEAPONTYPE_M16, WEAPONTYPE_SNIPERRIFLE };
    for (auto type : guns)
        CStreaming::RequestModel(CWeaponInfo::GetWeaponInfo(type)->m_nModelId, 0);
    CStreaming::LoadAllRequestedModels(false);
    for (auto type : guns) {
        const auto *info = CWeaponInfo::GetWeaponInfo(type);
        if (!CStreaming::HasModelLoaded(info->m_nModelId)) continue;
        int target = type == WEAPONTYPE_SHOTGUN ? 24 : info->m_nAmountofAmmunition * 3;
        int have = player.HasWeapon(type) ? player.GetWeapon(type).m_nAmmoTotal : 0;
        if (target > have) player.GiveWeapon(type, target - have);
    }
    if (player.HasWeapon(WEAPONTYPE_AK47))
        player.MakeChangesForNewWeapon(player.m_nSelectedWepSlot = WEAPONTYPE_AK47);
}

void RncMilsimControl(CPlayerPed &player)
{
    CPad *pad = CPad::GetPad(0);
    if (player.bInVehicle || pad->ArePlayerControlsDisabled() || player.DyingOrDead()) {
        selected = -1;
        trigger.release();
        return;
    }
    if (pad->GetFJustDown(5) && player.IsPedInControl() && !CDarkel::FrenzyOnGoing())
        RncMilsimLoadout(player);
    int type = player.GetWeapon()->m_eWeaponType;
    if (selected != type || !pad->RncRawFire()) trigger.release();
    selected = type;
    if (Selectable(type) && pad->GetCharJustDown('B') && !pad->RncRawFire())
        fireModes[type] = RncHandling::Mode((int(fireModes[type])+1)%3);
}
