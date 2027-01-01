#pragma once
#include <stdint.h>

// Latest completed world update. Only read this from a plugin callback.
// Positions and velocities are in the active player's native units. Model
// numbers are local to its loaded data. No pointer to a game object escapes.
typedef struct RncWorldState {
    uint32_t size;
    uint32_t flags;
    uint64_t ticks;
    uint64_t vehicle_ticks;
    uint64_t mission_ticks;
    uint32_t game_ms;
    int32_t vehicle_model;
    float position[3];
    float velocity[3];
} RncWorldState;

enum RncWorldFlags {
    RNC_WORLD_PLAYER = 1u,
    RNC_WORLD_VEHICLE = 2u,
    RNC_WORLD_MISSION = 4u,
    RNC_WORLD_POSITION_ONLY = 8u
};
