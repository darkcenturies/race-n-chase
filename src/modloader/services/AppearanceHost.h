#pragma once
#include "common.h"
#include "AppearanceService.h"
class CPed;
class CCutsceneObject;
bool Re3AppearanceActive();
// Keep the supplied Misty neck when the cutscene attaches its animated head.
bool Re3AppearancePreserveMistyNeck(RpAtomic*,uint32);
bool Re3AppearanceBuiltin(const char*);
bool Re3AppearanceAvailable(const char*);
bool Re3AppearanceSelectable(const char*);
bool Re3AppearanceReadChoice(unsigned,Re3AppearanceChoice&);
bool Re3AppearanceDescribe(const char*,Re3AppearanceChoice&);
RwTexture* Re3AppearanceLoadTexture(const char*);
RpClump* Re3AppearanceCreate(const char*,bool preview);
RpClump* Re3AppearanceDefaultActor(const char*);
RpClump* Re3AppearanceCutscenePlayer(uint32);
RpClump* Re3AppearanceOpeningAccomplice(uint32);
bool Re3AppearanceOpeningHead(RpClump*,uint32);
bool Re3AppearanceOpeningWeapon(RpClump*,uint32);
void Re3AppearanceAlignBankPistol(CCutsceneObject&);
void Re3AppearanceDestroy(RpClump*);
bool Re3AppearanceSetPlayer(CPed*,const char*);
bool Re3AppearanceRefreshPreview();
