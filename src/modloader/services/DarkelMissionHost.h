#pragma once
#include "DarkelMissionService.h"
class CPed;class CAutomobile;class CEntity;class COnscreenTimer;
const Re3DarkelMissionHost* Re3DarkelMissionNative();
void Re3DarkelRegisterModel();
void Re3DarkelUpdate();
void Re3DarkelReset();
void Re3DarkelPrepareSave();
void Re3DarkelSaveProgress(const char*);
void Re3DarkelLoadProgress(const char*);
void Re3DarkelPedKilled(CPed*,int weapon);
void Re3DarkelCarDestroyed(CAutomobile*,CEntity*);
void Re3DarkelTimerDisplay(COnscreenTimer*);
uint32_t Re3DarkelSpawnRewardCar(int32_t,const Re3DarkelPoint*,const Re3DarkelPlacement*,Re3DarkelToken*);
