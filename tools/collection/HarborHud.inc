#include "InterfaceHost.h"
namespace HarborHud {
static bool draw(CSprite2d* icons,int weapon){
    auto* api=static_cast<const InterfaceHud*>(InterfaceHost::service("harbor-hud"));
    if(!api || !FindPlayerPed())return false;
    auto* player=FindPlayerPed();
    auto* gun=player->GetWeapon();
    const int unit=weapon==WEAPONTYPE_FLAMETHROWER?10:1;
    const bool ammo=!CDarkel::FrenzyOnGoing() && !gun->IsTypeMelee();
    InterfaceStatus status{int(CClock::GetHours()),int(CClock::GetMinutes()),
        int(CWorld::Players[CWorld::PlayerInFocus].m_nVisibleMoney),
        int(player->m_fHealth+.5f),int(player->m_fArmour+.5f),player->m_pWanted->GetWantedLevel(),
        ammo?int(gun->m_nAmmoTotal)/unit:-1,int(gun->m_nAmmoInClip)/unit,int(FRAMECOUNTER&8)};
    auto canvas=InterfaceHost::canvas(&icons[Re3AlphaWeaponIconBase(weapon)]);
    api->draw(&canvas,&status);
    CFont::SetRightJustifyOff();CFont::SetCentreOff();CFont::SetPropOn();
    return true;
}
}
