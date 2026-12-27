// The included functions come from the staged engine. Only the world, clock
// and RenderWare transforms are replaced by deterministic test doubles.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdio>

#define ARRAY_SIZE(a) int(sizeof(a)/sizeof((a)[0]))
#define CHECK(expr) do { if(!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)
using int8 = signed char;
using int32 = int;
struct CVector {
    float x,y,z;
    CVector(float x=0,float y=0,float z=0): x(x),y(y),z(z) {}
    CVector operator-(CVector b) const { return {x-b.x,y-b.y,z-b.z}; }
};
struct CVehicle {
    CVector GetSpeed(CVector) { return {}; }
    int GetMatrix() { return 0; }
};
CVector Multiply3x3(CVector v,int) { return v; }
float Clamp(float f,float a,float b) { return std::clamp(f,a,b); }
float Abs(float f) { return std::abs(f); }
enum { FrVehicles, MI_DODO, MI_RHINO };
float ExtendedFrames(int) { return 1.f; }
float ExtendedDecay(int,float f) { return f; }
namespace CTimer {
    float fraction;
    float GetLogicalFrameFraction() { return fraction; }
}
#include "hinge.h"
enum eDoors { DOOR_BONNET, DOOR_BOOT, DOOR_FRONT_LEFT, DOOR_FRONT_RIGHT, DOOR_REAR_LEFT, DOOR_REAR_RIGHT };
enum { CAR_DOOR_LF, CAR_DOOR_RF, CAR_DOOR_LR, CAR_DOOR_RR, CAR_BONNET, CAR_BOOT };
enum { DOOR_STATUS_SWINGING };
#include "parts.inc"
struct CAutomobile : CVehicle {
    struct {
        int GetDoorStatus(eDoors) { return DOOR_STATUS_SWINGING; }
    } Damage;
    CDoor Doors[6];
    bool m_aCarNodes[6]={true,true,true,true,true,true};
    float drawn[6]={};
    int model=0;
    int GetModelIndex() { return model; }
    void SetDoorRotation(int component,eDoors,float angle) {
        CHECK(m_aCarNodes[component]);
        drawn[component]=angle;
    }
    void ProcessSwingingDoor(int32,eDoors);
    void StoreDoorAngles();
    void tick() {
#include "step.inc"
    }
    void draw(float t) {
        CTimer::fraction=t;
        int i;
#include "draw.inc"
    }
};
namespace VehicleDynamics { void DoorDetent(CAutomobile&,eDoors) {} }
#include "motion.inc"

int main() {
    for(int fps : {30,60,120,165,250}) {
        CAutomobile car;
        auto& door=car.Doors[DOOR_FRONT_RIGHT];
        door.Init(0.f,1.f,0,2);
        door.m_fAngVel=.3f;
        CDoor reference=door;
        int frame=0;
        for(int tick=0;tick<30;++tick) {
            car.StoreDoorAngles();
            float start=reference.m_fAngle;
            reference.Process(&car);
            car.tick();
            while(frame*30 < (tick+1)*fps) {
                float t=float(frame*30-tick*fps)/fps;
                car.draw(t);
                CHECK(door.m_fAngle==reference.m_fAngle && door.m_fAngVel==reference.m_fAngVel);
                CHECK(Abs(car.drawn[CAR_DOOR_RF]-(start+(reference.m_fAngle-start)*t))<1e-6f);
                ++frame;
            }
        }
        CHECK(frame==fps && car.drawn[CAR_DOOR_RF]!=door.m_fAngle);
        car.StoreDoorAngles();
        CHECK(car.drawn[CAR_DOOR_RF]==door.m_fAngle);
        car.draw(.5f);
        CHECK(car.drawn[CAR_DOOR_RF]==door.m_fAngle);
    }

    CAutomobile vehicle;
    for(auto& d:vehicle.Doors) { d.Init(0.f,1.f,0,2); d.m_fAngVel=.3f; }
    vehicle.model=MI_RHINO;
    vehicle.tick();
    for(auto& d:vehicle.Doors) CHECK(d.m_fAngle==0.f);
    vehicle.model=MI_DODO;
    vehicle.tick();
    CHECK(vehicle.Doors[DOOR_FRONT_LEFT].m_fAngle>0.f && vehicle.Doors[DOOR_FRONT_RIGHT].m_fAngle>0.f);
    CHECK(vehicle.Doors[DOOR_BONNET].m_fAngle==0.f && vehicle.Doors[DOOR_REAR_LEFT].m_fAngle==0.f);
    vehicle.m_aCarNodes[CAR_BOOT]=false;
    vehicle.model=0;
    vehicle.tick();
    CHECK(vehicle.Doors[DOOR_BOOT].m_fAngle==0.f && vehicle.Doors[DOOR_BONNET].m_fAngle>0.f);

    vehicle.StoreDoorAngles();
    auto car=&vehicle;
    struct Packet { int door_angles[2]; } record={{0,10}};
    auto vp=&record;
    constexpr float PI=3.14159265f;
    float oldLeft=vehicle.drawn[CAR_DOOR_LF];
#include "replay.inc"
    vehicle.draw(.5f);
    CHECK(oldLeft>0.f && vehicle.drawn[CAR_DOOR_LF]==oldLeft*.5f);
    vehicle.StoreDoorAngles();
    CHECK(vehicle.drawn[CAR_DOOR_LF]==0.f);
}
