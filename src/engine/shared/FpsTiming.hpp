#pragma once
#include <algorithm>
#include <cmath>

namespace gta2k {
constexpr float ReferenceStep = 50.0f / 30.0f;

// Preserve the complete 30 FPS affine update, not just its damping term.
inline float WalkAcceleration(float step) {
    return .07f * ReferenceStep * 2.0f * (1.0f - std::pow(.5f, step / ReferenceStep));
}
inline float SteeringBlend(float step) {
    return step >= ReferenceStep ? .2f * step
        : 1.0f - std::pow(1.0f - .2f * ReferenceStep, step / ReferenceStep);
}

// The engine's public vibration duration remains an integer. Keep the
// fractional time outside CPad so polling cannot round it away each frame.
class VibrationClock {
    float fraction = 0;
    int expected = -1;
public:
    int Advance(int remaining, float milliseconds) {
        if (remaining != expected || remaining <= 0) fraction = 0;
        milliseconds = std::isfinite(milliseconds) ? (std::max)(0.0f, milliseconds) : 0;
        const float elapsed = fraction + milliseconds;
        const int whole = static_cast<int>((std::min)(elapsed, 32767.0f));
        expected = (std::max)(0, remaining - whole);
        fraction = expected ? elapsed - whole : 0;
        return expected;
    }
};
}
