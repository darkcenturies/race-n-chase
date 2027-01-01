#pragma once

// Use the HUD clock so a paused game also pauses the transition.
struct E3LogoFade {
    struct Timing { unsigned gap, outMs, inMs; };
    float opacity = 0.0f;
    unsigned hold = 0;

    unsigned char update(bool occupied, unsigned elapsedMs, Timing timing)
    {
        if (occupied) {
            hold = timing.gap; // Bridge brief gaps between consecutive messages.
            opacity = timing.outMs ? opacity - float(elapsedMs) / timing.outMs : 0.0f;
            if (opacity < 0.0f) opacity = 0.0f;
        } else {
            const unsigned wait = elapsedMs < hold ? elapsedMs : hold;
            hold -= wait;
            opacity = timing.inMs ? opacity + float(elapsedMs - wait) / timing.inMs : 1.0f;
            if (opacity > 1.0f) opacity = 1.0f;
        }
        return static_cast<unsigned char>(opacity * 255.0f + 0.5f);
    }
};
