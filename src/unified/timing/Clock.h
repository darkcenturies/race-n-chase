#pragma once
#include <cmath>
#include <cstdint>

namespace rnc::timing {
// Fixed-step accumulator for plugin logic. As in Hezkore's CTimer, a long
// loading stall discards excess debt instead of simulating it after resume.
// This uses elapsed time. Only the player knows when its world is paused.
class Clock {
    double phase_ = 0;
public:
    struct Step { uint32_t count; double fraction; };
    Step advance(double seconds, uint32_t hz, uint32_t maxSteps) noexcept {
        if (!hz || !maxSteps || !std::isfinite(seconds) || seconds < 0) {
            phase_ = 0;
            return {};
        }
        phase_ += seconds * hz;
        if (phase_ >= double(maxSteps) + 1) {
            phase_ = 0;
            return {maxSteps, 0};
        }
        auto count = static_cast<uint32_t>(phase_);
        phase_ -= count;
        return {count, phase_};
    }
};
}
