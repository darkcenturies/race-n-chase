#include "RegionGrid.h"
#include <cstdio>
#include <cstring>
#include <cmath>

static float radarX, radarY;

bool Regions::SelectRadarGrid(const char* prefix, float x, float y)
{
    static int32 initial[64];
    static char active[18];
    if (!prefix) {
        if (!active[0]) return true;
        CRadar::RemoveRadarSections();
        std::memcpy(gRadarTxdIds, initial, sizeof(initial));
        active[0] = 0;
        radarX = radarY = 0.f;
        return true;
    }
    if (!*prefix || std::strlen(prefix) >= sizeof(active) || !std::isfinite(x) || !std::isfinite(y))
        return false;
    if (std::strcmp(active, prefix)) {
        int32 slots[64];
        for (int i = 0; i < 64; ++i) {
            char name[20];
            std::snprintf(name, sizeof(name), "%s%02d", prefix, i);
            slots[i] = CTxdStore::FindTxdSlot(name);
            if (slots[i] < 0) return false;
        }
        if (!active[0]) std::memcpy(initial, gRadarTxdIds, sizeof(initial));
        CRadar::RemoveRadarSections();
        std::memcpy(gRadarTxdIds, slots, sizeof(slots));
        std::memcpy(active, prefix, std::strlen(prefix) + 1);
    }
    radarX = x;
    radarY = y;
    return true;
}
