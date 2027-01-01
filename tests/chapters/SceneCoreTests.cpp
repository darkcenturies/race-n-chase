#include "SceneCore.h"
#include <random>
#include <cstdlib>
#include <vector>
static void sectors() {
    RncSectorCache cache{};
    RncSectorPlan plan, active;
    float points[6]{1, 2, 3, 4, 5, 6};
    if (RncSectorBegin(&cache, &plan, points, 3)) std::abort();
    plan.rows[plan.count++] = {-5, 11, 0};
    RncSectorCommit(&cache, &plan);
    if (!RncSectorBegin(&cache, &active, points, 3) || active.count != 1) std::abort();
    for (int i=0; i<RNC_PLAN_COUNT; ++i) {
        points[5] = float(i + 10);
        if (RncSectorBegin(&cache, &plan, points, 3)) std::abort();
        RncSectorCommit(&cache, &plan);
    }
    points[5] = 6;
    if (RncSectorBegin(&cache, &plan, points, 3) || active.rows[0].first != -5 ||
        active.rows[0].last != 11 || active.count != 1) std::abort();
    plan.count = RNC_PLAN_ROWS + 1;
    RncSectorCommit(&cache, &plan);
    if (RncSectorBegin(&cache, &plan, points, 3)) std::abort();
    if (RncSectorBegin(&cache, &plan, points, 9) || plan.points) std::abort();
}
int main() {
    sectors();
    std::mt19937_64 random(51);
    RncSceneBlock blocks[5]{};
    for (int i=0;i<8000;++i) {
        const int count = i%321;
        uint64_t roads[5];
        for(auto& mask : roads) mask = i%5==1 ? ~0ull : i%5==2 ? 0 : i%5==3 ? 0xaaaaaaaaaaaaaaaaull : random();
        for(int replay=0; replay<3; ++replay) {
            if (replay==2) roads[0] ^= 1;
            RncSceneBuild(blocks,roads,count);
            for (int pass=0; pass<2; ++pass) {
                std::vector<int> expected, got;
                for (int j=0; j<count; ++j)
                    if (int((roads[j/64]>>(j%64))&1)==pass) expected.push_back(j);
                for (int j=0; j<count; j+=64) {
                    auto& block=blocks[j/64];
                    int batches = pass ? block.roadBatches : block.worldBatches;
                    for(int k=0;k<batches;++k) {
                        auto b=block.batches[pass ? k : 63-k];
                        if (b.first>=b.end || b.end>block.count) std::abort();
                        for (int p=b.first; p<b.end; ++p) got.push_back(p+j);
                    }
                }
                if (got!=expected) std::abort();
            }
        }
    }
}
