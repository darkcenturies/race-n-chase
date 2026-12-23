#pragma once
#include <algorithm>
#include <cmath>

namespace extended {
struct BlurWeights {
    double current;
    double history;
};

// The original two overlays yield output = current * B + history * H.
// Exponentiating H by elapsed reference frames keeps the same real-time decay.
// Scale B with it to retain the original tinted steady-state brightness.
inline BlurWeights TimedBlurWeights(double tint, double overlay, double motion,
                                   double seconds) noexcept {
    tint = std::clamp(tint, 0.0, 1.0);
    overlay = std::clamp(overlay, 0.0, 1.0);
    motion = std::clamp(motion, 0.0, 1.0);
    const double history = overlay * tint * (1.0 - motion) + motion;
    const double current = (1.0 - overlay) * (1.0 - motion);
    if (!std::isfinite(seconds) || seconds <= 0.0) seconds = 1.0 / 30.0;
    if (history >= 1.0) return {0.0, 1.0};
    const double retention = history > 0.0 ? std::pow(history, seconds * 30.0) : 0.0;
    return {current * (1.0 - retention) / (1.0 - history), retention};
}

struct BlurFrame {
    double seconds;
    bool reset;
};

class BlurClock {
    double previous = 0.0;
    bool ready = false;
    bool active = false;
    int mode = 0;
public:
    void Reset() noexcept { ready = false; active = false; }
    BlurFrame Update(double now, bool enabled, int selectedMode, bool cameraCut) noexcept {
        const double elapsed = now - previous;
        const bool valid = ready && std::isfinite(now) && std::isfinite(elapsed) &&
                           elapsed > 0.0 && elapsed <= 0.25;
        const bool reset = (enabled || active) &&
                           (!valid || enabled != active || selectedMode != mode || cameraCut);
        previous = now;
        ready = std::isfinite(now);
        active = enabled;
        mode = selectedMode;
        return {valid && !reset ? elapsed : 1.0 / 30.0, reset};
    }
};
}
