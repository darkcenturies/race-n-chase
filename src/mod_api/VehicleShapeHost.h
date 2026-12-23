#pragma once
class CPhysical; class CEntity; class CAutomobile; class CVector;
void Re3VehicleShapeContact(CPhysical*,const CVector&,const CVector&,float,CEntity*);
void Re3VehicleShapeApply(CAutomobile&);
void Re3VehicleShapeReset(CEntity*);
void Re3VehicleShapeShutdown();
bool Re3VehicleShapeEnabled();
void Re3VehicleShapeSuspend(bool);
bool Re3VehicleShapeSuspended();
void Re3VehicleShapeConfigure(bool);
bool Re3VehicleWheelDetaches(float,float,bool,float);
