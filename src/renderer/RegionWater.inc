#include <cstdio>
#include <cmath>
#include <string>
#include <utility>
static float waterBaseX, waterBaseY;
#undef WATER_UNSIGN_X
#undef WATER_UNSIGN_Y
#undef WATER_SIGN_X
#undef WATER_SIGN_Y
#define WATER_UNSIGN_X(x) ((x) - waterBaseX + WATER_WIDTH/2)
#define WATER_UNSIGN_Y(y) ((y) - waterBaseY + WATER_HEIGHT/2)
#define WATER_SIGN_X(x) ((x) + waterBaseX - WATER_WIDTH/2)
#define WATER_SIGN_Y(y) ((y) + waterBaseY - WATER_HEIGHT/2)
#undef WATER_FROM_SMALL_SECTOR_X
#define WATER_FROM_SMALL_SECTOR_X(i) WATER_SIGN_X((i)*SMALL_SECTOR_SIZE)
#undef WATER_FROM_SMALL_SECTOR_Y
#define WATER_FROM_SMALL_SECTOR_Y(i) WATER_SIGN_Y((i)*SMALL_SECTOR_SIZE)
#undef WATER_FROM_LARGE_SECTOR_X
#define WATER_FROM_LARGE_SECTOR_X(i) WATER_SIGN_X((i)*LARGE_SECTOR_SIZE)
#undef WATER_FROM_LARGE_SECTOR_Y
#define WATER_FROM_LARGE_SECTOR_Y(i) WATER_SIGN_Y((i)*LARGE_SECTOR_SIZE)
#undef WATER_FROM_HUGE_SECTOR_X
#define WATER_FROM_HUGE_SECTOR_X(i) WATER_SIGN_X((i)*HUGE_SECTOR_SIZE)
#undef WATER_FROM_HUGE_SECTOR_Y
#define WATER_FROM_HUGE_SECTOR_Y(i) WATER_SIGN_Y((i)*HUGE_SECTOR_SIZE)
#undef WATER_FROM_EXTRAHUGE_SECTOR_X
#define WATER_FROM_EXTRAHUGE_SECTOR_X(i) WATER_SIGN_X((i)*EXTRAHUGE_SECTOR_SIZE)
#undef WATER_FROM_EXTRAHUGE_SECTOR_Y
#define WATER_FROM_EXTRAHUGE_SECTOR_Y(i) WATER_SIGN_Y((i)*EXTRAHUGE_SECTOR_SIZE)

// Load and validate an entire native grid before changing the current one.
// Rectangle coordinates are supplied in world space. nullptr restores the baseline.
bool CWaterLevel::SelectWaterGrid(const char* path, float x, float y)
{
    struct Grid {
        decltype(ms_nNoOfWaterLevels) count;
        decltype(ms_aWaterZs) heights;
        decltype(ms_aWaterRects) rects;
        decltype(aWaterBlockList) coarse;
        decltype(aWaterFineBlockList) fine;
    };
    static_assert(sizeof(Grid) == 21444);
    static Grid initial;
    static std::string active;
    if (!path && active.empty()) return true;
    if (path && (!*path || !std::isfinite(x) || !std::isfinite(y))) return false;
    if (path && active == path && x == waterBaseX && y == waterBaseY) return true;
    auto exchange = [](Grid& grid) {
        std::swap(ms_nNoOfWaterLevels, grid.count);
        std::swap(ms_aWaterZs, grid.heights);
        std::swap(ms_aWaterRects, grid.rects);
        std::swap(aWaterBlockList, grid.coarse);
        std::swap(aWaterFineBlockList, grid.fine);
    };
    if (!path) {
        exchange(initial);
        active.clear();
        waterBaseX = waterBaseY = 0.f;
        return true;
    }
    Grid next;
    auto* f = std::fopen(path, "rb");
    if (!f) return false;
    bool valid = std::fread(&next, sizeof(next), 1, f) == 1 && std::fgetc(f) == EOF && !std::ferror(f);
    std::fclose(f);
    if (!valid || next.count <= 0 || next.count > 48) return false;
    for (int i = 0; i < next.count; ++i) if (!std::isfinite(next.heights[i])) return false;
    for (auto& row : next.fine) for (auto v : row) if (v != NO_WATER && (v < 0 || v >= next.count)) return false;
    for (auto& row : next.coarse) for (auto v : row) if (v != NO_WATER && (v < 0 || v >= next.count)) return false;
    if (active.empty()) exchange(initial);
    exchange(next);
    active = path;
    waterBaseX = x;
    waterBaseY = y;
    return true;
}
