#include "RncPlugin.h"
#include <cstring>

// D2_KK contains Love and player tracks only. Place a silent attendant with
// the normal idle after the camera spline and existing actors are set up.
RNC_EXPORT const char* Extra(const char* scene,int& index,float& x,float& y,float& z,float& angle) {
    if(!scene || _stricmp(scene,"D2_KK")) return nullptr;
    index=1;
    x=44.6075f;
    y=-18.775f;
    z=.075f;
    angle=-.2f;
    return "butler";
}
