#pragma once

class CAnimBlendAssociation;
class CWeapon;
bool RncMilsimCrouched();
void RncMilsimReload(CWeapon *weapon, CAnimBlendAssociation *clip);
class CPed;
class CVector;
bool RncMilsimMuzzle(CPed *ped, CVector &point);
