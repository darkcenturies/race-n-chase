#pragma once
class CPed;
class CVector;
class CVehicle;
void Re3FirstPersonCinematic(CPed*,bool,CVector&,CVector&,float);
void Re3FirstPersonOffset(CPed*,CVehicle*,CVector&);
void Re3FirstPersonSideRecoil(CVector&,CVector&);
void Re3FirstPersonMenuSync();
void Re3FirstPersonMenuChanged(signed char,signed char);
void Re3FirstPersonOffsetChanged(float,float);
extern signed char Re3FirstPersonRecoilEnabled,Re3FirstPersonCinematicEnabled;
extern float Re3FirstPersonOffsetX,Re3FirstPersonOffsetY,Re3FirstPersonOffsetZ;
