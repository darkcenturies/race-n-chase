#include "RncPlugin.h"
RNC_EXPORT bool Eligible(bool player, bool skinned, bool visible) {
    return !player && !skinned && visible;
}
RNC_EXPORT float CollisionRadius() { return .135f; }
RNC_EXPORT void Turn(int direction, float& scale, float& z) {
    scale = direction == 2 ? -.075f : .075f;
    z = .025f;
}
