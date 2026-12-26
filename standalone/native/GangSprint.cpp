#include "RncPlugin.h"
#include <cstring>

RNC_EXPORT const char* Run() { return "sprint_civi"; }
RNC_EXPORT float Cycle(const char* clip, float length)
{
    // Match the native run_gang1 root velocity with the faster sprint keys.
    return !_stricmp(clip, Run()) ? length / (5.87775678f / 9.45615602f) : length;
}
