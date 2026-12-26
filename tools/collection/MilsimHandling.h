#pragma once
#include <cmath>

namespace RncHandling {
// Each bucket counts intact spare magazines with that many rounds. This
// also handles very large scripted grants without allocation in the frame loop.
struct Magazines {
    int count[129] = {};
    int reserve = 0, capacity = 0;
    int exchange(int clip, int total, int size) {
        if (size < 2 || size > 128 || clip < 0 || clip > size || total <= clip)
            return clip;
        const int available = total - clip;
        if (capacity != size || available < reserve) {
            *this = {};
            capacity = size;
        }
        // External grants (pickups, scripts, load) supply new magazines.
        int added = available - reserve;
        count[size] += added / size;
        if (added % size) ++count[added % size];
        int next = size;
        while (next && !count[next]) --next;
        if (!next) return clip;
        --count[next];
        if (clip) ++count[clip];
        reserve = total - next;
        return next;
    }
};

enum Mode { Automatic, Single, Burst };
struct Trigger {
    int fired = 0;
    bool permits(Mode mode) const {
        return mode == Automatic || fired < (mode == Single ? 1 : 3);
    }
    void release() { fired = 0; }
};

// A difference of exponentials gives each shot a short rise and a longer
// recovery. Apply only the change in offset so mouse compensation survives.
struct Recoil {
    float pitch = 0, yaw = 0, rise = 0, side = 0, recovery = 9;
    unsigned index = 0;
    void shot(float amount, float rate) {
        const float pattern[] = { .18f,-.27f,.32f,.11f,-.21f,-.14f,.29f,-.18f };
        if (amount > .15f - pitch - rise) amount = .15f - pitch - rise;
        if (amount <= 0) return;
        rise += amount;
        side += amount * pattern[index++ % 8];
        recovery = rate;
    }
    void step(float &vertical, float &horizontal, float dt) {
        if (dt <= 0 || (pitch == 0 && yaw == 0 && rise == 0 && side == 0)) return;
        const float fast = std::exp(-65.f*dt), slow = std::exp(-recovery*dt);
        const float oldPitch = pitch, oldYaw = yaw;
        pitch = (pitch + rise) * slow - rise * fast;
        yaw = (yaw + side) * slow - side * fast;
        rise *= fast;
        side *= fast;
        if (pitch + rise < .000001f) pitch = yaw = rise = side = 0;
        vertical += pitch - oldPitch;
        horizontal += yaw - oldYaw;
    }
};
}
