#pragma once
#include "RncWorldState.h"

// Shared by the game adapters. No allocation, world scanning or simulation
// on presentation frames. A missed render still counts every world step.
inline void RncUpdateWorld(RncWorldState& world, uint32_t ms, bool available,
                           bool mission, int model, float x, float y, float z,
                           float vx, float vy, float vz) {
    ++world.ticks;
    world.game_ms = ms;
    world.flags = 0;
    if (mission) {
        ++world.mission_ticks;
        world.flags |= RNC_WORLD_MISSION;
    }
    if (available) world.flags |= RNC_WORLD_PLAYER;
    if (available && model >= 0) {
        ++world.vehicle_ticks;
        world.flags |= RNC_WORLD_VEHICLE;
    }
    world.vehicle_model = available ? model : -1;
    world.position[0] = available ? x : 0;
    world.position[1] = available ? y : 0;
    world.position[2] = available ? z : 0;
    world.velocity[0] = available ? vx : 0;
    world.velocity[1] = available ? vy : 0;
    world.velocity[2] = available ? vz : 0;
}
