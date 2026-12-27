#pragma once

#include <algorithm>
#include <cstddef>

namespace gta2k::streaming {

constexpr std::size_t MiB=1024*1024;
constexpr std::size_t SmallCacheLimit=512*MiB;

inline std::size_t LegacyBudget(std::size_t available){
    return (std::max)(50*MiB, available>10*MiB?(available-10*MiB)/2:0);
}

inline std::size_t Budget(std::size_t total,std::size_t available,std::size_t commitAvailable,
                          std::size_t resident = 0){
    // The engine counts archive sectors. Decoded assets, render resources
    // and other applications also need room in physical RAM and commit.
    const auto reserve=(std::max)(2*1024*MiB,total/8);
    const auto headroom=(std::min)(available,commitAvailable);
    const auto remaining=headroom>reserve?headroom-reserve:0;
    // Allow a city working set when the preferred reserve absorbs the rest
    // of the headroom. This allowance uses at most 12.5% of headroom.
    const auto workingSet=(std::min)(SmallCacheLimit,headroom/8);
    // Windows already excluded committed allocations from the free sample.
    // At low headroom, keep the first GiB for other allocations and allow
    // only a fraction of the balance to fund additional archive bytes.
    constexpr auto emergencyReserve = 1024 * MiB;
    const auto cautiousGrowth = headroom > emergencyReserve ? (headroom - emergencyReserve) / 8 : 0;
    const auto growth = (std::max)(remaining, (std::min)(SmallCacheLimit, cautiousGrowth));
    const auto limit = total - total / 4;
    resident = (std::min)(resident, limit);
    const auto target = resident + (std::min)(growth, limit - resident);
    return (std::max)(50*MiB,(std::min)((std::max)(target,workingSet),limit));
}

inline int VehicleModelTarget(std::size_t budget, int slots){
    const auto extra = budget > 50*MiB ? (budget - 50*MiB) / (3*MiB) : 0;
    return static_cast<int>((std::min)(std::size_t(slots), 12 + extra));
}

inline std::size_t SpaceBeforeLoad(std::size_t budget,std::size_t request){
    return request<budget?budget-request:0;
}

inline bool WithinRoadWorkingSet(float dx, float dy, float boundRadius, float distance) {
    const float reach = distance + (std::max)(boundRadius, 0.f);
    return dx * dx + dy * dy <= reach * reach;
}

}
