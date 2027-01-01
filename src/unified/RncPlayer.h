#pragma once
#include <stdint.h>

// Windows x64. All pointers belong to the host and live until run returns.
// One game per process. Never pass CRT objects across toolchain boundaries.
#define RNC_PLAYER_ABI 1u
struct RncPlayerContext {
    uint32_t abi;
    uint32_t size;
    const char* dataUtf8;
    const char* userUtf8;
    void (*onFrame)(void*);
    void* opaque;
};
struct RncPlayer {
    uint32_t abi;
    uint32_t size;
    uint32_t game;
    int (*run)(const RncPlayerContext*);
};
typedef const RncPlayer* (*RncQueryPlayerFn)(void);
