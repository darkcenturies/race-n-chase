#pragma once

// Input is sampled on the mission clock. Nothing is selected by a timeout.
// Entering the shot with a button held or both actions pressed requires release.
struct BetaDamChoice {
    enum Result { Waiting, Execute, WalkAway };
    bool armed = false;
    bool retreating = false;
    unsigned began = 0;

    Result Poll(unsigned now, bool fire, bool back, unsigned holdMs)
    {
        if (!fire && !back) {
            armed = true;
            retreating = false;
        } else if (fire && back) {
            armed = retreating = false;
        } else if (armed) {
            if (fire) return Execute;
            if (!retreating) {
                began = now;
                retreating = true;
            }
            if (now - began >= holdMs) return WalkAway;
        }
        return Waiting;
    }
};
