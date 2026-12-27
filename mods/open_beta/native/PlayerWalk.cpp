#include "RncPlugin.h"
RNC_EXPORT float WalkTarget(float speed, bool held) {
    return held && speed > .95f ? .95f : speed;
}
RNC_EXPORT int WalkGroup(int current, int player, int gait) {
    return current == player ? gait : current;
}
