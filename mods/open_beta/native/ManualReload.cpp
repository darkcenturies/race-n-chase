#include "RncPlugin.h"

// Return the requested animation. The host owns the animation association,
// weapon timer and completion callback.
RNC_EXPORT int ReloadAnimation(bool reloading, unsigned clip, unsigned capacity, unsigned total,
    int attack, int pistol, int rifle, int pistolReload, int rifleReload, int other) {
    if (reloading || !clip || clip >= capacity || total == clip) return -1;
    return attack == pistol ? pistolReload : attack == rifle ? rifleReload : other;
}
