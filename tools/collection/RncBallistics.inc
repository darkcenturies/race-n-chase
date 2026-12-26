// Included by Weapon.cpp. Keep the native firing, reload and damage paths.
// Only the time and place at which a round resolves are changed.
#include "RncMilsimAnimations.h"
namespace RncBallistics {
struct Sight {
    CVector origin;
    CVector target;
};

// The world query reads global switches. Never leave them set for a subsequent
// camera, pedestrian or vehicle query, including on an obstruction.
static bool Sweep(CEntity *owner, const CVector &a, const CVector &b, CColPoint &point, CEntity *&entity)
{
    CEntity *ignored = CWorld::pIgnoreEntity;
    const bool tyres = CWorld::bIncludeCarTyres, dead = CWorld::bIncludeDeadPeds;
    CWorld::pIgnoreEntity = owner;
    CWorld::bIncludeCarTyres = !CollectionFeatures::IiiBeta();
    CWorld::bIncludeDeadPeds = true;
    const bool hit = CWorld::ProcessLineOfSight(a, b, point, entity, true, true, true, true, true, true, false);
    CWorld::bIncludeDeadPeds = dead;
    CWorld::bIncludeCarTyres = tyres;
    CWorld::pIgnoreEntity = ignored;
    return hit;
}

static CVector HandMuzzle(CPed *ped, const CWeaponInfo *info)
{
    if (!ped->m_rwObject) return ped->GetPosition();
    CVector muzzle;
    if (RncMilsimMuzzle(ped, muzzle)) return muzzle;
    muzzle = info->m_vecFireOffset;
    // The classic scope stores its offset along body +Y, whereas the hand
    // transform uses +X for the bore. Respect already hand-oriented offsets.
    if (ped->GetWeapon()->m_eWeaponType == WEAPONTYPE_SNIPERRIFLE &&
        Abs(muzzle.x) < 0.001f && muzzle.y > 0.0f)
        muzzle = CVector(muzzle.y, 0.0f, muzzle.z);
    Re3CharacterWeaponPoint(ped->GetClump(), ped->bInVehicle ? -1 : ped->m_wepModelID, muzzle);
    ped->TransformToNode(muzzle, PED_HANDR);
    return muzzle;
}

// Extend projectile life only. AI acquisition still reads weapon.dat. The
// native sniper used 16 * 25 units/second for 1 s, despite a 100-unit table.
static float Range(eWeaponType type, float configured)
{
    switch (type) {
    case WEAPONTYPE_COLT45:
    case WEAPONTYPE_MAGNUM:
    case WEAPONTYPE_SILENCEDPISTOL:
    case WEAPONTYPE_UZI:
    case WEAPONTYPE_SILENCEDUZI: return Max(70.0f, configured);
    case WEAPONTYPE_SHOTGUN:     return Max(40.0f, configured);
    case WEAPONTYPE_AK47:
    case WEAPONTYPE_M16:         return Max(200.0f, configured);
    case WEAPONTYPE_SNIPERRIFLE: return Max(400.0f, configured);
    default:                     return configured;
    }
}

static Sight Aim(CPed *ped, const CVector &muzzle, float range, bool scoped = false)
{
    if (!ped->m_rwObject) return {muzzle, muzzle};
    range = Range(ped->GetWeapon()->m_eWeaponType, range);
    CVector source, target;
    CCam &cam = TheCamera.Cams[TheCamera.ActiveCam];
#ifdef EX_FIRST_PERSON
    scoped |= cam.Mode == CCam::MODE_REAL_1ST_PERSON;
#endif
    if (scoped) {
        source = cam.Source;
        target = source + cam.Front * range;
    } else {
        TheCamera.Find3rdPersonCamTargetVector(range, muzzle, source, target);
    }
    // A clipped barrel may end up on the far side of the wall. Start a
    // blocked shot at the chest so the very first sweep resolves that wall.
    CVector chest;
    ped->m_pedIK.GetComponentPosition(chest, PED_MID);
    CColPoint point;
    CEntity *entity = nil;
    if (Sweep(ped, chest, muzzle, point, entity))
        return {chest, muzzle};
    // This camera ray chooses a convergence point only. The physical round
    // still has to get there from the animated muzzle through open space.
    if (Sweep(ped, source, target, point, entity)) {
        if (DotProduct(point.point - muzzle, target - source) <= 0.0f)
            return {source, target};
        target = point.point;
    }
    return {muzzle, target};
}

// World units / game second. Game tuning, independent of render frequency.
static float Speed(eWeaponType type)
{
    switch (type) {
    case WEAPONTYPE_COLT45:
    case WEAPONTYPE_SILENCEDPISTOL: return 300.0f;
    case WEAPONTYPE_UZI:
    case WEAPONTYPE_SILENCEDUZI:    return 360.0f;
    case WEAPONTYPE_SHOTGUN:        return 375.0f;
    case WEAPONTYPE_MAGNUM:         return 420.0f;
    case WEAPONTYPE_AK47:           return 715.0f;
    case WEAPONTYPE_M16:            return 900.0f;
    case WEAPONTYPE_SNIPERRIFLE:    return 830.0f;
    default:                        return 780.0f;
    }
}

static bool Fire(CEntity *owner, eWeaponType type, Sight sight, int mountedDamage = 0)
{
    if (owner->IsPed() && !owner->m_rwObject) return false;
    if (owner->IsPed() && owner != FindPlayerPed()) {
        CVector chest;
        static_cast<CPed *>(owner)->m_pedIK.GetComponentPosition(chest, PED_MID);
        CColPoint point;
        CEntity *obstacle = nil;
        if (Sweep(owner, chest, sight.origin, point, obstacle))
            sight = {chest, sight.origin};
    }
    const CVector line = sight.target - sight.origin;
    const float distance = line.Magnitude();
    if (!(distance > 0.0001f)) return false;
    const float range = mountedDamage ? distance : Range(type, CWeaponInfo::GetWeaponInfo(type)->m_fRange);
    if (!(range > 0.f)) return false;
    const float speed = mountedDamage ? 780.0f : Speed(type);
    return CBulletInfo::AddBullet(owner, type, sight.origin, line * (speed / distance),
                                  range / speed, mountedDamage);
}
} // namespace RncBallistics
