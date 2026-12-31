#pragma once
#include "AnimationId.h"

class CEntity;
class CObject;
class CVector;
class CMatrix;
bool Re3AlphaWeaponHandOffset(int model, CMatrix& offset);
bool Re3ThrowTimeBomb(CEntity* owner, const CVector& source, float power);
bool Re3TimeBombFusePoints(CObject&, CVector (&points)[2][12]);
void Re3RenderTimeBombFuse(CObject& object);
void Re3UpdateAlphaWeapons();
void Re3ResetAlphaWeapons();
bool Re3AlphaWeaponSuppressed(int weapon);
int Re3AlphaWeaponIconBase(int weapon);
const char* Re3AlphaWeaponIconName(int weapon);
const char* Re3AlphaWeaponIconFile();

class CPlayerPed;
class CPed;
class CWeapon;
void Re3MinigunShot(CWeapon& weapon, CEntity& shooter, const CVector& source);
void Re3ClearAlphaWeaponPoses(CPed& ped, bool switching = false);
void Re3UpdateHeldWeaponPose(CPed& ped);
void Re3RenderAlphaWeapon(CPed& ped);
void Re3AlphaWeaponRemoved(CPed& ped);
AnimationId Re3ViceCityGunReload(AnimationId fire);
AnimationId Re3ViceCityGunCrouch(AnimationId alternate);
void Re3ViceCityCrouchLoop(float& start, float& end);
void Re3UpdateMineCarry(CPlayerPed& ped);
