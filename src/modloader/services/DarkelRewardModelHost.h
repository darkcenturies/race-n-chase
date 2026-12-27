#pragma once
class CPed;class CEntity;class CProjectile;class CVector;
bool Re3DarkelRewardModelReady(int index);
void Re3DarkelRewardEntityModel(CEntity*,int index);
bool Re3DarkelJarProjectileModel(CProjectile*);
bool Re3DarkelJarHandPosition(CPed*,CVector&);
void Re3DarkelWeaponModel(CPed*);
void Re3DarkelJarHandRender(CPed*);
void Re3DarkelRewardModelsReset();
