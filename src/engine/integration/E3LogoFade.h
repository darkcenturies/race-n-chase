#pragma once

// Use the HUD clock so a paused game also pauses the transition.
struct E3LogoFade {
    float opacity = 0.0f;
    unsigned hold = 0;

    unsigned char update(bool occupied, unsigned elapsedMs)
    {
        if (occupied) {
            hold = 120; // Bridge brief gaps between consecutive messages.
            opacity -= elapsedMs / 100.0f;
            if (opacity < 0.0f) opacity = 0.0f;
        } else {
            const unsigned wait = elapsedMs < hold ? elapsedMs : hold;
            hold -= wait;
            opacity += (elapsedMs - wait) / 250.0f;
            if (opacity > 1.0f) opacity = 1.0f;
        }
        return static_cast<unsigned char>(opacity * 255.0f + 0.5f);
    }
};
