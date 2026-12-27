// An airborne head remains a CObject. Only change the material response,
// never send a ped animation, damage or speech event to this object.
#pragma once
#include "Game.h"
#include "Particle.h"

bool BetaDetachedHead(CEntity *entity);

namespace BetaHeadImpact {
inline void spray(CEntity *target, const CColPoint &hit, int count)
{
    if (!CGame::nastyGame || !target->GetIsOnScreen()) return;
    CVector direction = (hit.point - target->GetPosition()) * .01f;
    direction.z = .01f;
    for (int i = 0; i < count; ++i)
        CParticle::AddParticle(PARTICLE_BLOOD_SMALL, hit.point, direction);

    // One brief burst at the entry point, aimed clear of the pavement.
    CVector jet = .035f * hit.normal;
    jet.z = .055f;
    for (int i = 0; i < 4; ++i)
        CParticle::AddParticle(PARTICLE_BLOOD_SPURT, hit.point, jet);
}

inline uint8 sound(CEntity *target, const CColPoint &hit, int count)
{
    if (!BetaDetachedHead(target)) return SCRIPT_SOUND_BULLET_HIT_GROUND_2;
    spray(target, hit, count);
    return SCRIPT_SOUND_BETA_HEAD_HIT;
}
}
