#pragma once
#include "WeaponBindings.h"

// Apply the same wrist-space attachment to rigid and skinned characters.
inline bool Re3WeaponGrip(int model, CMatrix& offset) {
    const auto& grips=WeaponBindings::Get().grips;
    auto it=grips.find(WeaponBindings::Inventory(model));
    if (it==grips.end()) return false;
    const auto& m=it->second;
    offset.SetUnity();
    offset.GetRight()=CVector(m[0],m[1],m[2]);
    offset.GetForward()=CVector(m[3],m[4],m[5]);
    offset.GetUp()=CVector(m[6],m[7],m[8]);
    offset.GetPosition()=CVector(m[9],m[10],m[11]);
    return true;
}
