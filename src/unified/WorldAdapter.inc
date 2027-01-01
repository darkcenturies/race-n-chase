// Included once per in-process player, in the same TU as its active context.
#include "WorldFeed.h"
extern "C" __declspec(dllexport) unsigned RncWorldVersion() { return 1; }

bool RncWorldListening() {
    return active && active->size >= sizeof(RncPlayerContext) && active->world;
}

void RncWorldStep(unsigned ms, bool available, bool mission, int model,
                  float x, float y, float z, float vx, float vy, float vz) {
    if (RncWorldListening())
        RncUpdateWorld(*active->world, ms, available, mission, model, x, y, z, vx, vy, vz);
}
