#include "RncPlugin.h"

// Keep running the original VM. End on release of the scripted camera,
// cancellation or the maximum fast-forward duration.
RNC_EXPORT bool Advance(bool active, bool eligible, bool pressed)
{
    static bool armed, pending;
    static unsigned remaining;
    if (active) {
        if (eligible && remaining && --remaining) return true;
        armed = pending = false;
        return false;
    }
    const bool start = eligible && armed && (pending || pressed);
    pending = eligible && !armed && pressed;
    if (start) remaining = 30 * 90;
    armed = eligible;
    return start;
}
