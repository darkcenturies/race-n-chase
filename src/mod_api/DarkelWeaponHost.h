#pragma once
#include "DarkelWeaponService.h"
class CPed;class CPlayerPed;class CWeapon;class CPad;class CEntity;class CPickup;class CRect;class CRGBA;class CProjectile;class CVector;
const Re3DarkelWeaponHost* Re3DarkelWeaponNative();
const Re3DarkelWeaponService* Re3DarkelWeapons();
uint32_t Re3DarkelSelectedWeapon();
int Re3DarkelWeaponAmmo(uint32_t);
CWeapon* Re3DarkelCurrentWeapon(CPed*,CWeapon* ordinary);
void Re3DarkelBeforeWeaponSelect(CPed*);
void Re3DarkelWeaponsCleared(CPed*);
bool Re3DarkelWeaponSwitch(CPlayerPed*,CPad*);
void Re3DarkelWeaponsUpdate(uint32_t completed);
void Re3DarkelWeaponsReset();
void Re3DarkelWeaponsPrepareSave();
void Re3DarkelWeaponsAfterSave();
void Re3DarkelGrantWeapon(uint32_t,int);
void Re3DarkelLoadWeaponAmmo(int,int,uint32_t selection);
void Re3DarkelReward(int job);
bool Re3DarkelCollectReward(CPickup*,CPlayerPed*);
void Re3DarkelPickupModel(CEntity*);
uint32_t Re3DarkelPickupKind(CEntity*);
const Re3DarkelModelFiles* Re3DarkelWeaponFiles(uint32_t);
const char* Re3DarkelWeaponIconFile();
const char* Re3DarkelWeaponIconName();
bool Re3DarkelWeaponIcon(const CRect&,const CRGBA&);
void Re3DarkelWeaponIconsShutdown();
void Re3DarkelCancelJarThrow();
bool Re3DarkelJarInHand();
