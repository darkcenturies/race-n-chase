#pragma once
#include "BuskerService.h"
class CPed;class CVector;
const Re3BuskerService* Re3BuskerApi();
void Re3BuskersUpdate();
void Re3BuskersClear();
void Re3BuskersReset();
void Re3BuskersPause();
bool Re3BuskerPose(CPed*);
bool Re3BuskerLocation(CVector&);
bool Re3BuskerArrival(CVector&);
bool Re3BuskersEnabled();
void Re3BuskersConfigure(bool);
