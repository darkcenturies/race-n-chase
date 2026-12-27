#pragma once
#include <cstdint>

// Groups match the [HighFrameRate] switches under Features.HighFrameRateFixes.
enum ExtendedFrameRateGroup : int {
    FrVehicles,
    FrPedestrians,
    FrWeapons,
    FrCamera,
    FrEffects,
    FrAudio,
    FrInterface,
    FrGroupCount
};

// Called once per frame from CTimer::Update with the unscaled frame time.
void ExtendedFrameRateUpdate(double realMilliseconds) noexcept;
// True when this group's high frame rate corrections are active.
bool ExtendedFrameRate(int group) noexcept;
void NativeFPSInstalled() noexcept;
// True once per 30 FPS game frame, or every frame when the group is off.
bool ExtendedTick(int group) noexcept;
// Counts 30 FPS game frames, or returns CTimer's frame counter when off.
uint32_t ExtendedTickCounter(int group) noexcept;
// Elapsed 30 FPS frames for this step, or 1 when off.
float ExtendedFrames(int group) noexcept;
// A per-frame multiplier over the elapsed 30 FPS frames, unchanged when off.
float ExtendedDecay(int group, float perFrame) noexcept;
// The fraction a per-frame blend factor covers over the elapsed 30 FPS frames.
float ExtendedBlend(int group, float perFrame) noexcept;
// Unscaled elapsed 30 FPS frames, for menus and other paused screens.
float ExtendedRealFrames(int group) noexcept;
// Ground-support probe step, retaining each collision substep's 30 FPS reach.
float ExtendedSupportTimeStep(int group) noexcept;
// Keeps sub-millisecond vibration time outside the engine's integer CPad field.
int ExtendedVibrationDuration(int pad, int remaining) noexcept;
