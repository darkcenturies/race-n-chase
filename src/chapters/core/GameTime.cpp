#include "GameTime.h"
#include "CoreTrace.h"
#include "../sim/Simulation.h"

extern "C" uint32_t RncGameTimeAdvance(RncGameTimeState* state, uint32_t nowMs,
                                        uint32_t minuteMs, uint32_t quickMinutes, uint32_t flags)
{
    RncCoreHit(2);
    const auto result = rnc::sim::advanceClock(
        {state->tick, state->hours, state->minutes},
        {nowMs, minuteMs, quickMinutes, (flags & RNC_TIME_FROZEN) != 0,
         (flags & RNC_TIME_FAST) != 0, (flags & RNC_TIME_FAST_STEP) != 0,
         (flags & RNC_TIME_HOLD) != 0, (flags & RNC_TIME_SIGNED) != 0});
    *state = {result.tick, result.hours, result.minutes, result.seconds};
    return result.dayPassed ? 1u : 0u;
}

extern "C" int32_t RncGameTimeMinutesUntil(uint8_t hour, uint8_t minute,
                                           uint8_t targetHour, uint8_t targetMinute)
{
    RncCoreHit(2);
    const int32_t delta = (targetHour - hour) * 60 + targetMinute - minute;
    return delta < 0 ? delta + 24 * 60 : delta;
}

extern "C" int32_t RncGameTimeInRange(uint8_t hour, uint8_t begin, uint8_t end)
{
    RncCoreHit(2);
    return begin > end ? (hour >= begin || hour < end) : (hour >= begin && hour < end);
}

extern "C" float RncGameTimePhase(uint32_t minutes, uint32_t seconds)
{
    RncCoreHit(2);
    return (static_cast<float>(minutes) + static_cast<float>(seconds) / 60.0f) / 60.0f;
}

extern "C" void RncGameTimeBlend(float timePhase, float weatherPhase, RncGameTimeWeights* out)
{
    RncCoreHit(2);
    out->first = 1.0f - timePhase;
    out->second = timePhase;
    out->previous = 1.0f - weatherPhase;
    out->next = weatherPhase;
    out->joint[0] = out->first * out->previous;
    out->joint[1] = timePhase * out->previous;
    out->joint[2] = out->first * weatherPhase;
    out->joint[3] = timePhase * weatherPhase;
}
