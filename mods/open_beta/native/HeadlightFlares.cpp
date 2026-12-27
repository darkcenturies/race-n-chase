#include "RncPlugin.h"
#include "BetaHeadlightFlares.h"

RNC_EXPORT int Fade(int fade, float angle, float distance, float x, float y)
{
    return BetaHeadlightFade(fade, angle, distance, x, y);
}
