// Included after the native impact helpers in Weapon.cpp. Never keep raw
// pointers to an owner between frames; pool handles include a generation.
bool CBulletInfo::AdvanceRound()
{
    CEntity *owner = m_vehicleOwner ? static_cast<CEntity *>(CPools::GetVehicle(m_ownerRef))
                                   : static_cast<CEntity *>(CPools::GetPed(m_ownerRef));
    if (!owner) return false;
    const float dt = Min(CTimer::GetTimeStepInSeconds(), m_flightLeft);
    if (dt <= 0.0f) return true;
    CVector start = m_vecPosition;
    CVector end = start + m_vecSpeed * dt;
    end.z -= 4.905f * dt * dt;
    m_vecSpeed.z -= 9.81f * dt;
    m_flightLeft -= dt;

    CColPoint point = {};
    CEntity *hit = nil;
    if (RncBallistics::Sweep(owner, start, end, point, hit)) {
        end = point.point;
#ifdef EX_BREAKABLE_WINDSHIELDS
        CWeapon::CheckForShootingVehicleOccupant(&hit, &point, m_eWeaponType, start, end);
#endif
    } else {
        hit = nil;
    }

    // Only the real player sniper should satisfy a sniper-specific script box.
    if (m_eWeaponType == WEAPONTYPE_SNIPERRIFLE && owner == FindPlayerPed()) {
        extern bool bPlayerSniperBullet;
        extern CVector PlayerSniperBulletStart, PlayerSniperBulletEnd;
        bPlayerSniperBullet = true;
        PlayerSniperBulletStart = start;
        PlayerSniperBulletEnd = end;
    }
    CVector spark;
    if (!m_vehicleOwner && owner == FindPlayerPed() && (end - start).MagnitudeSqr() > 0.0001f &&
        CHeli::TestBulletCollision(&start, &end, &spark, 4)) {
        for (int j = 0; j < 16; ++j)
            CParticle::AddParticle(PARTICLE_SPARK, spark, CVector(0,0,0));
        ++ms_hits;
        return false;
    }
    m_vecPosition = end;
    // Avoid a zero-length extra query at exact multiples of the update
    // period. At the fastest muzzle speed this epsilon is under a millimetre.
    if (!hit && m_flightLeft > 0.000001f && Abs(end.x) < 1960.f && Abs(end.y) < 1960.f)
        return true;
    if (hit) ++ms_hits;
    if (m_mountedDamage) {
        RncMountedImpact(&m_origin, &end, m_mountedDamage, hit, point);
        return false;
    }
    CWeapon weapon;
    weapon.m_eWeaponType = m_eWeaponType;
    if (m_vehicleOwner) {
        RncDriveByImpact(static_cast<CAutomobile *>(owner), m_origin, end, weapon.GetInfo(), hit, point);
        return false;
    }
    if (hit && hit == static_cast<CPed *>(owner)->m_leader) return false;
    CVector2D ahead(m_vecSpeed.x, m_vecSpeed.y);
    ahead.Normalise();
    if (m_eWeaponType == WEAPONTYPE_SHOTGUN)
        RncPelletImpact(owner, &m_origin, end, ahead, m_eWeaponType, weapon.GetInfo(), hit, point);
    else
        weapon.DoBulletImpact(owner, hit, &m_origin, &end, &point, ahead);
    return false;
}
