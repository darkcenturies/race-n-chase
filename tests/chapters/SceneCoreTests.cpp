#include "SceneCore.h"
#include <random>
#include <cstdlib>
#include <vector>
int main() {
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
