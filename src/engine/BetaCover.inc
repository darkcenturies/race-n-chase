// An exiting officer can pause behind the actual door he used. Never move
// him through a wall or disable a scripted objective. Keep native attack,
// obstruction, weapon range and arrest decisions in ProcessObjective.
#include "Pools.h"
namespace BetaCover {
static bool suitable(CPed *ped, CVehicle *car, eDoors door)
{
    if (!car || car->GetModelIndex()!=MI_POLICE || car->VehicleCreatedBy==MISSION_VEHICLE ||
        car->m_fHealth<=300.f || car->m_pCarFire || car->GetUp().z < .85f ||
        car->IsDoorMissing(door) || car->IsDoorClosed(door)) return false;
    auto *player=FindPlayerPed();
    if (!player || player->InVehicle() || player->DyingOrDead() || !player->m_pWanted ||
        player->m_pWanted->IsIgnored() || player->m_pWanted->GetWantedLevel()<2 ||
        player->GetWeapon()->IsTypeMelee() || CCullZones::NoPolice()) return false;
    const auto toTarget=player->GetPosition()-ped->GetPosition();
    return BetaPress::Eligible(car->m_vecMoveSpeed.MagnitudeSqr(),
        DotProduct(toTarget,car->GetForward()),toTarget.MagnitudeSqr());
}

static bool begin(CPed *ped, CVehicle *car, eDoors door)
{
    if (ped->m_nPedType!=PEDTYPE_COP || ped->CharCreatedBy==MISSION_CHAR ||
        (door!=DOOR_FRONT_LEFT && door!=DOOR_FRONT_RIGHT) ||
        !BetaPress::Doors() || !suitable(ped,car,door)) return false;
    static auto start=RncPlugin::resolve<void(*)(int,int,int,unsigned)>("PoliceDoorCover","Begin");
    if (!start) return false;
    start(CPools::GetPedRef(ped),CPools::GetVehicleRef(car),door,CTimer::GetTimeInMilliseconds());
    return true;
}

static bool hold(CPed *ped)
{
    if (ped->m_nPedType!=PEDTYPE_COP || ped->CharCreatedBy==MISSION_CHAR || ped->InVehicle() ||
        ped->m_pedInObjective!=FindPlayerPed() || ped->GetWeapon()->IsTypeMelee()) return false;
    if (!BetaPress::Doors()) return false;
    using Query=bool(*)(void*,int,int,float&,float&,float&);
    static auto hold=RncPlugin::resolve<bool(*)(int,unsigned,void*,Query)>("PoliceDoorCover","Hold");
    return hold && hold(CPools::GetPedRef(ped),CTimer::GetTimeInMilliseconds(),ped,
        [](void* context,int ref,int door,float& side,float& forward,float& z) {
            auto* ped=static_cast<CPed*>(context);
            auto* car=CPools::GetVehicle(ref);
            if(!suitable(ped,car,eDoors(door)))return false;
            const auto v=ped->GetPosition()-car->GetPosition();
            side=DotProduct(v,car->GetRight())*(door==DOOR_FRONT_LEFT?-1.f:1.f);
            forward=DotProduct(v,car->GetForward());
            z=v.z;
            return true;
        });
}
}
