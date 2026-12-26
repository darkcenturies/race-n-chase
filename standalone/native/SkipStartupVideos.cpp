#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "RncPlugin.h"

// Shared by every launch mode, including presets with an empty asset list.
// The missing key is the upgrade path for existing installations.
RNC_EXPORT bool Enabled(const char* ini)
{
    return GetPrivateProfileIntA("Game", "SkipStartupVideos", 1, ini) != 0;
}

RNC_EXPORT bool SetEnabled(const char* ini, bool enabled)
{
    return WritePrivateProfileStringA("Game", "SkipStartupVideos", enabled ? "1" : "0", ini) != FALSE;
}
