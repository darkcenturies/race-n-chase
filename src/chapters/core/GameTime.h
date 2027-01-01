#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Value copies only. Chapters own the actual clock, save format and calendar.
typedef struct RncGameTimeState {
    uint32_t tick;
    uint8_t hours;
    uint8_t minutes;
    uint16_t seconds;
} RncGameTimeState;

enum RncGameTimeFlag {
    RNC_TIME_FROZEN = 1,
    RNC_TIME_FAST = 2,
    RNC_TIME_FAST_STEP = 4,
    RNC_TIME_HOLD = 8,
    RNC_TIME_SIGNED = 16
};

// Returns one for a normal day rollover. A manual clock change does not
// advance the calendar or award a day to the chapter's statistics.
uint32_t RncGameTimeAdvance(RncGameTimeState* state, uint32_t nowMs,
                            uint32_t minuteMs, uint32_t quickMinutes, uint32_t flags);
int32_t RncGameTimeMinutesUntil(uint8_t hour, uint8_t minute, uint8_t targetHour, uint8_t targetMinute);
int32_t RncGameTimeInRange(uint8_t hour, uint8_t begin, uint8_t end);
float RncGameTimePhase(uint32_t minutes, uint32_t seconds);

// Keep separate time and weather weights for chapters using two sequential
// blends, and joint coefficients for chapters using a single four-way blend.
typedef struct RncGameTimeWeights {
    float first, second, previous, next;
    float joint[4];
} RncGameTimeWeights;
void RncGameTimeBlend(float timePhase, float weatherPhase, RncGameTimeWeights* out);

#ifdef __cplusplus
}
#endif
