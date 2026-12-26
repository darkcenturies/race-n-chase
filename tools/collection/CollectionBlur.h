#pragma once
#include "BlurTiming.hpp"

// Hezkore reports elapsed render time in 30 Hz frames, including frames
// without a logical update. Each history image belongs to one camera mode.
struct CollectionBlur {
    // CMBlur::OverlayRender clamps the second overlay to 30/255 when
    // ordinary gameplay supplies zero extra alpha. This is the final weight.
    static constexpr unsigned strength = 30;
    // Letterbox drawing writes 80 or 150 even on an ordinary camera.
    // Use the same exposure as gameplay. Retain the game's shake input.
    static unsigned alpha(unsigned requested, bool cinematic) {
        return cinematic || !requested ? strength : requested;
    }

    // We blend only the two most recent clean exposures. Long recursive
    // trails are especially conspicuous at high refresh rates. Use the same
    // 16% maximum contribution from the previous exposure as Collection.
    static extended::BlurWeights weights(unsigned motion, double seconds) {
        const auto w = extended::TimedBlurWeights(1.0, 0.0, motion / 255.0, seconds);
        const double history = w.history > 0.16 ? 0.16 : w.history;
        return {1.0 - history, history};
    }

    struct View {
        double x, y, z, fx, fy, fz;
        bool cinematic;
        // A script can jump between two poses without changing the camera
        // mode. Reject a jump of over 4 units or roughly 30 degrees in a frame.
        bool jumped(const View& old) const {
            const double dx = x - old.x, dy = y - old.y, dz = z - old.z;
            return cinematic != old.cinematic || dx*dx + dy*dy + dz*dz > 16.0 ||
                   fx*old.fx + fy*old.fy + fz*old.fz < 0.8660254;
        }
    };
    View previousView{};
    unsigned previousFrame = 0;
    int previousMode = 0;
    bool active = false;

    extended::BlurFrame update(unsigned frame, double length, bool enabled,
                               int mode, bool cut, const View& view) {
        const bool valid = length > 0 && length <= 7.5;
        const bool reset = enabled != active || (enabled &&
            (!valid || cut || previousMode != mode || frame != previousFrame + 1 ||
             view.jumped(previousView)));
        previousView = view;
        previousFrame = frame;
        previousMode = mode;
        active = enabled;
        return {valid ? length / 30.0 : 1.0 / 30.0, reset};
    }
};
