// Isolated native fixture. Run in a temporary directory.
#include <cassert>
#include <cmath>
#include <filesystem>
#include <random>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
using int32 = int32_t;
struct CRadar {
    inline static int removes;
    static void RemoveRadarSections() { ++removes; }
};
struct CTxdStore {
    static int FindTxdSlot(const char* name) {
        int n;
        if (std::sscanf(name,"alpha%d",&n)==1) return n+100;
        if (std::sscanf(name,"beta%d",&n)==1) return n+200;
        if (std::sscanf(name,"incomplete%d",&n)==1 && n!=63) return n+300;
        return -1;
    }
};
int32 gRadarTxdIds[64];
#include "../src/engine/RegionRadar.inc"

#define NO_WATER -128
#define WATER_WIDTH 4096.f
#define WATER_HEIGHT 4096.f
#define SMALL_SECTOR_SIZE 32
#define LARGE_SECTOR_SIZE 64
#define HUGE_SECTOR_SIZE 128
#define EXTRAHUGE_SECTOR_SIZE 256
struct CWaterLevel {
    inline static int32 ms_nNoOfWaterLevels;
    inline static float ms_aWaterZs[48], ms_aWaterRects[48][4];
    inline static int8_t aWaterBlockList[64][64], aWaterFineBlockList[128][128];
    static bool SelectWaterGrid(const char*, float, float);
};
#include "../src/renderer/RegionWater.inc"

static void fixture(const char* name, float height, int8_t last, size_t length=21444)
{
    char bytes[21445]{};
    int32 count = 1;
    std::memcpy(bytes, &count, sizeof(count));
    std::memcpy(bytes+4, &height, sizeof(height));
    bytes[21443] = last;
    auto* out = std::fopen(name, "wb");
    assert(out && std::fwrite(bytes, length, 1, out) == 1);
    std::fclose(out);
}
int main()
{
    namespace fs = std::filesystem;
    const auto cwd = fs::current_path();
    const auto work = fs::temp_directory_path() / ("rnc-regions-" + std::to_string(std::random_device{}()));
    if (!fs::create_directory(work)) return 1;
    fs::current_path(work);
    using Regions::SelectRadarGrid;
    for (int i=0; i<64; ++i) gRadarTxdIds[i] = i+1;
    assert(SelectRadarGrid("alpha", 8, 32));
    assert(SelectRadarGrid("alpha", 8, 32));
    assert(CRadar::removes == 1 && radarX == 8 && radarY == 32);
    assert(!SelectRadarGrid("incomplete", 32, 96));
    assert(gRadarTxdIds[0] == 100 && gRadarTxdIds[63] == 163 && radarX == 8);
    assert(SelectRadarGrid("beta", 3, 0) && gRadarTxdIds[63] == 263);
    assert(SelectRadarGrid(nullptr, 0, 0) && radarX == 0 && gRadarTxdIds[63] == 64);
    assert(SelectRadarGrid(nullptr, 0, 0) && CRadar::removes == 3);

    using W = CWaterLevel;
    W::ms_aWaterZs[0] = 4;
    fixture("a.wat", 13, NO_WATER);
    fixture("b.wat", 15, 0);
    assert(W::SelectWaterGrid("a.wat", 32, 4096));
    assert(W::ms_aWaterZs[0] == 13 && W::aWaterFineBlockList[127][127] == NO_WATER);
    assert(WATER_UNSIGN_X(-2016.f)==0 && WATER_UNSIGN_Y(2048.f)==0);
    assert(WATER_FROM_SMALL_SECTOR_X(64)==32 && WATER_FROM_HUGE_SECTOR_Y(16)==4096);
    fixture("bad.wat", 17, 1);
    assert(!W::SelectWaterGrid("bad.wat", -16, 0));
    fixture("bad.wat", 17, 0, 21443);
    assert(!W::SelectWaterGrid("bad.wat", 32, 0));
    fixture("bad.wat", 17, 0, 21445);
    assert(!W::SelectWaterGrid("bad.wat", 32, 0));
    fixture("bad.wat", std::numeric_limits<float>::infinity(), 0);
    assert(!W::SelectWaterGrid("bad.wat", 32, 0));
    assert(W::ms_aWaterZs[0] == 13 && waterBaseY == 4096);
    assert(W::SelectWaterGrid("b.wat", -8, 0));
    assert(W::ms_aWaterZs[0] == 15 && waterBaseX == -8);
    assert(W::SelectWaterGrid(nullptr, 0, 0));
    assert(W::ms_aWaterZs[0] == 4 && waterBaseX == 0);
    assert(W::SelectWaterGrid(nullptr, 0, 0));
    fs::remove("a.wat"); fs::remove("b.wat"); fs::remove("bad.wat");
    fs::current_path(cwd);
    fs::remove(work);
}
