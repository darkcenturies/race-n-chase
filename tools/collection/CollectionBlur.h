#pragma once
#include "BlurTiming.hpp"

// Hezkore reports elapsed render time in 30 Hz frames, including frames
// without a logical update. Each history image belongs to one camera mode.
struct CollectionBlur {
    // CMBlur::OverlayRender clamps the second overlay to 30/255 when
    // ordinary gameplay supplies zero extra alpha. This is the final weight.
    static constexpr unsigned strength = 30;
    unsigned previousFrame = 0;
    int previousMode = 0;
    bool active = false;

    extended::BlurFrame update(unsigned frame, double length, bool enabled,
                               int mode, bool cut) {
        const bool valid = length > 0 && length <= 7.5;
        const bool reset = enabled != active || (enabled &&
            (!valid || cut || previousMode != mode || frame != previousFrame + 1));
        previousFrame = frame;
        previousMode = mode;
        active = enabled;
        return {valid ? length / 30.0 : 1.0 / 30.0, reset};
    }
};
