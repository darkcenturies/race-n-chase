#pragma once
#include "CollectionFeatures.h"

inline bool RncMilsimEnabled()
{
    static const bool active = CollectionFeatures::Enabled("GTA_COLLECTION_MILSIM");
    return active;
}

class CPlayerPed;
class CWeapon;
void RncMilsimControl(CPlayerPed &player);
void RncMilsimReset();
void RncMilsimResetAim();
void RncMilsimStep(float &pitch, float &yaw, float dt);
float RncMilsimLift();
bool RncMilsimCanFire();
bool RncMilsimMagazine(int type);
const char *RncMilsimMode(int type);
void RncMilsimLoadout(CPlayerPed &player);
