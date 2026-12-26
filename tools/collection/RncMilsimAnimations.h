#pragma once

class CAnimBlendAssociation;
class CWeapon;
bool RncMilsimCrouched();
void RncMilsimReload(CWeapon *weapon, CAnimBlendAssociation *clip);
class CPed;
class CVector;
bool RncMilsimMuzzle(CPed *ped, CVector &point);

namespace RncMotion {
// If the trigger lies exactly at the loop start, the residual time must
// still cross it once on the first update after a wrap.
inline float Previous(float time, float step, float start, bool wrapped)
{
    return wrapped ? start : time - step;
}

inline float Restart(float time, float start, float end)
{
    const float carry = time - end;
    return start + (carry > 0.0f && carry < end - start ? carry : 0.0f);
}

// Law of cosines. Reject a collapsed arm and avoid a singular elbow at
// both reach limits. The caller supplies the bend plane and square root.
struct Elbow {
    float distance, axial, radiusSquared;
};
inline bool Solve(float upper, float lower, float requested, Elbow &result)
{
    if (upper < .02f || lower < .02f || requested < .01f) return false;
    const float nearLimit = (upper > lower ? upper - lower : lower - upper) + .002f;
    const float farLimit = upper + lower - .002f;
    const float d = requested < nearLimit ? nearLimit : requested > farLimit ? farLimit : requested;
    const float axial = (upper * upper - lower * lower + d * d) / (2 * d);
    const float r2 = upper * upper - axial * axial;
    result = {d, axial, r2 > 0.0f ? r2 : 0.0f};
    return true;
}
}
