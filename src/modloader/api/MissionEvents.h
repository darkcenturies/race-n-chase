#pragma once
#include "DarkelService.h"

struct MissionEvents {
    bool (*vanBegin)();
    int (*vanTick)(uint32_t);
    void (*vanEnd)();
    bool (*story)();
    void (*endShot)();
    bool (*inShot)();
    bool (*holdShot)(uint32_t);
    void (*startShot)(int,Re3DarkelPoint,uint32_t);
};
