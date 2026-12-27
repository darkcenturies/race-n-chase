#pragma once
#include "DarkelService.h"
class CPed;
class CVector;
const Re3DarkelService* Re3CampaignDarkel();
const Re3DarkelGasHost* Re3DarkelGasNative();
void Re3DarkelGasExpose(CPed*,const CVector&);
void Re3DarkelGasUpdate();
void Re3DarkelGasReset();
Re3DarkelToken Re3DarkelPedToken(CPed*);
CPed* Re3DarkelNativePed(const Re3DarkelToken*);
Re3DarkelPed Re3DarkelPedFacts(CPed*);
