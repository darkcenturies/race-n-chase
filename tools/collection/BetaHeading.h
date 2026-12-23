#pragma once
#include "BetaHud.h"

namespace BetaHud {
bool automaticShadow();
struct CounterInk {
    bool previous;
    CounterInk();
    ~CounterInk();
};
const Ramp* headingRamp(int bank, const CRGBA& colour);
}
