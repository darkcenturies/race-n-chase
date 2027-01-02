#pragma once

#include <math.h>

// Main-thread observation only. The pad still owns every hardware read, click,
// wheel transition, smoothing setting and accumulated simulation delta.
namespace rnc { namespace live {
struct Pair {
    float x, y;
};

inline Pair pairOf(float x, float y) {
    const Pair p = {x, y};
    return p;
}

struct Input {
    Pair pending, consumed, radians;
    const void* owner;
    bool ready;

    void reset() { *this = Input(); }

    void motion(float dx, float dy) {
        pending.x += dx;
        pending.y += dy;
    }
    void read() {
        pending = Pair();
        ready = true;
        owner = 0;
    }
    void follow(const void* active, Pair gain, Pair sample) {
        if (!ready) return;
        owner = active;
        radians = gain;
        consumed = sample;
    }
    Pair correction(const void* active, float fraction, Pair unread) const {
        if (!active || active != owner || !ready || !(fraction >= 0 && fraction <= 1)) return Pair();
        // The picture already includes fraction of the last tick. Carry just
        // the missing part so that crossing a step cannot apply a delta twice.
        return pairOf((unread.x + (1 - fraction)*consumed.x)*radians.x,
                (unread.y + (1 - fraction)*consumed.y)*radians.y);
    }
};

// One per chapter, accessed only from the event, game and picture code on
// the same thread. No callback from the GPU worker uses this state.
inline Input& mouse() {
    static Input state;
    return state;
}

// Turn a temporary render pose around the camera's focus, preserving lens,
// handedness, roll and subject position. Reject an unbounded move, a pole
// crossing or a camera clipped close enough that a preview could jump outside
// its near plane. The next tick owns collision queries and camera constraints.
struct Rotation {
    float hx, hy, cp, sp, cy, sy;

    template<class Vector>
    void apply(Vector& v) const {
        const float h=v.x*hx+v.y*hy;
        const float delta=h*(cp-1)-v.z*sp;
        const float vx=v.x+hx*delta, vy=v.y+hy*delta;
        v.x=cy*vx-sy*vy;
        v.y=sy*vx+cy*vy;
        v.z=v.z*cp+h*sp;
    }
};

template<class Vector, class Point>
bool orbit(Vector& right, Vector& forward, Vector& up, Vector& position,
           const Point& focus, const Point& source, float nearPlane, Pair turn) {
    if (!(turn.x || turn.y) || !(nearPlane > 0) || !isfinite(nearPlane)) return false;
    const float x = focus.x-source.x, y = focus.y-source.y, z = focus.z-source.z;
    const float radius = sqrtf(x*x+y*y+z*z);
    const float horizontal = sqrtf(forward.x*forward.x+forward.y*forward.y);
    if (!(radius > nearPlane && horizontal > 0) || !isfinite(radius) ||
        !isfinite(horizontal) || !isfinite(forward.z)) return false;
    const float travel = radius*(fabsf(turn.x)+fabsf(turn.y));
    if (!(travel <= nearPlane)) return false;
    const float cp=cosf(turn.y), sp=sinf(turn.y), cy=cosf(turn.x), sy=sinf(turn.x);
    if (!(horizontal*cp-forward.z*sp > 0)) return false;
    const float hx=forward.x/horizontal, hy=forward.y/horizontal;
    const Rotation rotation = {hx, hy, cp, sp, cy, sy};
    const Vector before=forward;
    rotation.apply(right);
    rotation.apply(forward);
    rotation.apply(up);
    position.x+=(before.x-forward.x)*radius;
    position.y+=(before.y-forward.y)*radius;
    position.z+=(before.z-forward.z)*radius;
    return true;
}
}}
