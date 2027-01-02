#pragma once
#include <stdint.h>

// Positions stay in their owner's coordinate space. The native renderer still
// transforms emitter-local points, billboards sprites and computes view trails.
struct RncParticlePose {
    float x,y,z;
    float size, degrees, alpha, intensity, age;
};

// One entry per native slot. Never carry a raw emitter pointer past a tick.
struct RncParticleStep {
    RncParticlePose start, end;
    uint32_t tick;
    float duration;

    void reset() { duration = 0.0f; }
    void capture(uint32_t frame, float delta, const RncParticlePose& from, const RncParticlePose& to) {
        start = from;
        end = to;
        tick = frame;
        duration = delta;
    }
};

// Sample each axis lazily, in native draw order. A repeated presentation
// consumes no extra random numbers. Reset even on same-tick pool reuse.
struct RncParticleStretch {
    uint32_t tick;
    float value[2];
    bool sampled[2];

    void reset() { sampled[0] = sampled[1] = false; }
    template<class Draw>
    float sample(uint32_t frame, bool vertical, Draw draw) {
        if (tick != frame) {
            tick = frame;
            reset();
        }
        if (!sampled[vertical]) {
            value[vertical] = draw();
            sampled[vertical] = true;
        }
        return value[vertical];
    }
};

// A projected trail measures motion over a simulation step. Drawing the same
// step again must not consume the previous screen coordinates a second time.
struct RncParticleTrail {
    uint32_t tick;
    float length, rotation;
    bool valid;

    void reset() { valid = false; }
    bool replay(uint32_t frame, float& distance, float& angle) const {
        if (!valid || tick != frame) return false;
        distance = length;
        angle = rotation;
        return true;
    }
    void record(uint32_t frame, float distance, float angle) {
        tick = frame;
        length = distance;
        rotation = angle;
        valid = true;
    }
};

// Returns zero for missing, stale or edited state. Output remains untouched
// in that case, so callers can take the original presentation path.
extern "C" int RncParticleSample(const RncParticleStep* step, uint32_t tick,
                                const RncParticlePose* current, float fraction, RncParticlePose* out);
