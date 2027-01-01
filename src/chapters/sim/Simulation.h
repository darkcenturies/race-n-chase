#pragma once

#include <cstdint>

namespace rnc::sim {

// The chapter owns its clock, stat counters and any calendar. This step
// consumes simulation time, never wall time or the number of rendered frames.
struct Clock {
    std::uint32_t tick;
    std::uint8_t hours;
    std::uint8_t minutes;
};

struct ClockInput {
    std::uint32_t nowMs;
    std::uint32_t minuteMs;
    unsigned quickMinutes; // Manual advance, or zero. Does not increment day stats.
    bool frozen;           // Pause and discard elapsed time.
    bool fast;             // Reset the tick to now on each advance.
    bool fastStep;         // Gate fast advances by a simulation clock edge.
    bool hold;             // Keep the current hour and tick even if overdue.
    bool signedElapsed;    // Treat small timer rewinds as negative elapsed time.
};

struct ClockResult : Clock {
    std::uint16_t seconds;
    bool dayPassed;
};

constexpr ClockResult advanceClock(Clock current, ClockInput input) noexcept
{
    ClockResult result{current, 0, false};
    if (!input.minuteMs) return result;

    // Unsigned subtraction matches the wrapping 32-bit simulation timer.
    // Biasing both sides expresses signed comparison without a narrowing cast.
    const std::uint32_t elapsed = input.nowMs - current.tick;
    const auto bias = input.signedElapsed ? 0x80000000u : 0u;
    const bool due = (elapsed ^ bias) > (input.minuteMs ^ bias);
    const bool manual = input.quickMinutes != 0;
    const bool timed = !input.frozen && !input.hold && (due || (input.fast && input.fastStep));

    if (manual || input.frozen || (timed && input.fast))
        result.tick = input.nowMs;
    else if (timed)
        result.tick += input.minuteMs;

    // Take one clock step per call, even when several minutes are owed.
    // Crossing an hour discards the excess manual minutes by design.
    if (manual || timed) {
        result.minutes = static_cast<std::uint8_t>(current.minutes + (manual ? input.quickMinutes : 1u));
        if (result.minutes >= 60) {
            result.minutes = 0;
            if (++result.hours >= 24) {
                result.hours = 0;
                result.dayPassed = !manual;
            }
        }
    }

    // Preserve the original precision and the strict '>' boundary: seconds
    // can reach 60 before the next update advances the clock.
    result.seconds = static_cast<std::uint16_t>((input.nowMs - result.tick) * 60u / input.minuteMs);
    return result;
}

// projectedSpeed is the wheel's contact velocity along its forward axis.
// Supply a unit step when the caller integrates angular velocity separately.
// Only a rolling wheel requires a nonzero radius.
constexpr float wheelRotation(bool spinning, bool fixed, float projectedSpeed, float radius,
                              float spinRate, float step) noexcept
{
    const float rate = spinning ? spinRate : fixed ? 0.0f : -projectedSpeed / radius;
    return rate * step;
}

} // namespace rnc::sim
