#pragma once

// A borrowed, synchronous service table. Do not retain frame-local budgets
// or pass native entities across compiler ABIs.
struct RncFrameOps {
    void (*advanceClock)();
    void (*weather)();
    int (*scripts)();
    void (*collision)();
    void (*trains)();
    void (*airTraffic)();
    void (*events)();
    void (*effects)();
    void (*fire)();
    void (*population)(void*);
    void (*weapons)();
    int (*inCutscene)();
    void (*parkedCars)();
    int (*inReplay)();
    void (*cranes)();
    void (*clouds)();
    void (*waterCannons)();
    void (*hud)();
    void (*replay)();
    void (*world)();
    void (*afterWorld)();
    void (*timeAndCamera)();
    void (*cullZones)();
    void (*gameLogic)();
    void (*bridge)();
    void (*sunAndMoon)();
    void (*coronas)();
    void (*shadows)();
    void (*traffic)(void*);
};

struct RncScriptOps {
    int (*stopped)();
    void* (*next)(void*);
    void (*step)(void*,void*);
    int (*active)(void*);
};

extern "C" int RncSimulate(const RncFrameOps*, void* budget);
extern "C" void RncRunScripts(const RncScriptOps*, void* head, void* elapsed);

extern "C" float RncWheelStep(int spinning, int locked, float speed, float radius, float step);
extern "C" int RncScriptReady(unsigned now, unsigned wake);
extern "C" void RncRunUntilYield(void* script, int (*command)(void*));
