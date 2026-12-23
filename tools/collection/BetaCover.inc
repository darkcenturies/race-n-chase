// An exiting officer can pause behind the actual door he used. Never move
// him through a wall or disable a scripted objective. Keep native attack,
// obstruction, weapon range and arrest decisions in ProcessObjective.
#include "Pools.h"
namespace BetaCover {
struct Stop {
    int officer, car;
    eDoors door;
    uint32 start;
    bool active;
};
static Stop stops[16];
static unsigned next;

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
    stops[next++ % 16]={CPools::GetPedRef(ped),CPools::GetVehicleRef(car),door,
                       CTimer::GetTimeInMilliseconds(),true};
    return true;
}

static bool hold(CPed *ped)
{
    if (ped->m_nPedType!=PEDTYPE_COP || ped->CharCreatedBy==MISSION_CHAR || ped->InVehicle() ||
        ped->m_pedInObjective!=FindPlayerPed() || ped->GetWeapon()->IsTypeMelee()) return false;
    for (auto &s: stops) {
        if (!s.active) continue;
        if (uint32(CTimer::GetTimeInMilliseconds()-s.start)>=3400u) { s.active=false; continue; }
        if (s.officer!=CPools::GetPedRef(ped)) continue;
        auto *car=CPools::GetVehicle(s.car);
        if (!BetaPress::Doors() || !suitable(ped,car,s.door)) { s.active=false; continue; }
        const auto relative=ped->GetPosition()-car->GetPosition();
        const float side=DotProduct(relative,car->GetRight())*(s.door==DOOR_FRONT_LEFT?-1.f:1.f);
        if (side<.72f || side>2.5f || Abs(DotProduct(relative,car->GetForward()))>1.55f ||
            Abs(relative.z)>1.8f) { s.active=false; continue; }
        return true;
    }
    return false;
}
}
