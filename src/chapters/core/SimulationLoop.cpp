#include "SimulationLoop.h"
#include "CoreTrace.h"
#ifdef RNC_STORY_RUNTIME
#include "ModCore.h"
#endif

#ifdef RNC_CORE_TRACE
#include <cstdlib>
extern "C" void RncStoryEvent(const char*,int);
static const bool tracing = std::getenv("RNC_CHAPTER_TRACE") != nullptr;
void RncCoreHit(unsigned subsystem) {
    if (!tracing) return;
    static const char* const names[] = {"simulation", "motion", "clock", "visibility", "scripts", "wheel", "dispatch",
        "render", "stream", "mods", "gpu_draw", "gpu_skip", "gpu_submit", "gpu_present", "vehicle", "routes",
        "contact", "ped", "cull", "scene", "scene_replay", "gpu_group", "material_batch",
        "sector_replay", "hiz_test", "hiz_reject", "geometry_queue", "geometry_batch", "gpu_record", "gpu_replay",
        "model_lookup", "model_rebuild"};
    constexpr auto count = sizeof(names)/sizeof(*names);
    static thread_local unsigned counts[count]{};
    if (subsystem >= count) return;
    const unsigned calls = ++counts[subsystem];
    if (calls && (calls & (calls-1)) == 0)
        RncStoryEvent(names[subsystem],static_cast<int>(calls));
}
#endif

extern "C" void RncMaterialCombined() { RncCoreHit(22); }

extern "C" int RncSimulate(const RncFrameOps* f, void* budget) {
    RncCoreHit(0);
    f->advanceClock();
    f->weather();
    // A restore may require additional script ticks before an actor exists.
    if (!f->scripts()) return 0;
    f->collision();
    f->trains();
    f->airTraffic();
    f->events();
    f->effects();
    f->fire();
    f->population(budget);
    f->weapons();
    if (!f->inCutscene()) f->parkedCars();
    if (!f->inReplay()) f->cranes();
    f->clouds();
    f->waterCannons();
    f->hud();
    f->replay();
    f->world();
    f->afterWorld();
#ifdef RNC_STORY_RUNTIME
    RncModTick();
#endif
    f->timeAndCamera();
    f->cullZones();
    // Recheck after the replay and world steps. Playback can end mid-tick.
    if (!f->inReplay()) f->gameLogic();
    f->bridge();
    f->sunAndMoon();
    f->coronas();
    f->shadows();
    if (!f->inReplay()) f->traffic(budget);
    return 1;
}

extern "C" void RncRunScripts(const RncScriptOps* ops, void* current, void* elapsed) {
    RncCoreHit(4);
    while (current && !ops->stopped()) {
        // The current script can remove itself, terminate the following
        // script or insert new work at the head. Never follow it after step.
        void* next = ops->next(current);
        ops->step(current,elapsed);
        if (next && !ops->active(next)) break;
        current = next;
    }
}

#include "../sim/Simulation.h"
extern float ChapterWheelRate();
extern "C" float RncWheelStep(int spinning, int locked, float speed, float radius, float step) {
    RncCoreHit(5);
    return rnc::sim::wheelRotation(spinning != 0, locked != 0, speed, radius, ChapterWheelRate(), step);
}

extern "C" int RncScriptReady(unsigned now, unsigned wake) {
    // Zero cancels the wait. Deadlines less than half a 32-bit timer cycle
    // away compare correctly even across the millisecond clock rollover.
    static_assert(sizeof(unsigned) == 4);
    return wake == 0 || now - wake < 0x80000000u;
}

extern "C" void RncRunUntilYield(void* script, int (*command)(void*)) {
    RncCoreHit(6);
    while (!command(script)) {}
}
