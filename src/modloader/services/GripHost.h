#pragma once
#include "common.h"
class CPed;
void Re3CharacterUpdateGrips(RpClump*);
void Re3CharacterPreviewGrips(RpClump*);
void Re3CharacterPrepareGrips(RpClump*,int weapon,bool inVehicle,bool driveBy=false);
void Re3CharacterFitWeapon(RpClump*,int weapon,bool inVehicle);
void Re3CharacterFitCutsceneWeapon(RpClump*);
void Re3CharacterWeaponAttachment(RpClump*,int weapon,const RwMatrix* hand,RwMatrix* weaponMatrix);
void Re3CharacterWeaponPoint(RpClump*,int weapon,CVector&);
bool Re3CharacterDriveByGrip(CPed*);
