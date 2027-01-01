#include "ModCore.h"
#include "CoreTrace.h"
#include "../../unified/WorldFeed.h"
#include "../../unified/mods/Profile.h"
#include <memory>
#include <stdexcept>

namespace {
struct Session {
    // The address passed to each plugin must remain valid through stop().
    RncWorldState world{};
    rnc::unified::PluginSet plugins;
    bool dispatching = false;
    bool stopRequested = false;

    Session() {
        world.size = sizeof(world);
        world.vehicle_model = -1;
    }
};

// One active chapter on the simulation thread. No per-step allocations or
// filesystem calls. Explicit shutdown is required even on early native exits.
std::unique_ptr<Session> active;
bool changing = false;
struct Transition {
    Transition() { changing = true; }
    ~Transition() { changing = false; }
};
} // namespace

namespace rnc::chapters {
bool startMods(const std::filesystem::path& install, uint32_t chapter,
               const std::filesystem::path& data, const std::filesystem::path& user,
               const std::wstring& profile) {
    if (changing || active) throw std::runtime_error("A chapter mod session is already running");
    if (profile.empty()) return false;
    Transition transition;
    const auto selected = unified::readProfile(install, profile);
    if (selected.plugins.empty()) return false;
    auto pending = std::make_unique<Session>();
    pending->plugins.load(selected, chapter, data, user, false, &pending->world);
    if (pending->plugins.empty()) return false;
    active = std::move(pending);
    return true;
}
} // namespace rnc::chapters

extern "C" void RncModWorld(const RncWorldState* snapshot) {
    if (active && !active->dispatching && snapshot && snapshot->size >= sizeof(RncWorldState)) {
        active->world = *snapshot;
        active->world.size = sizeof(RncWorldState);
    }
}

// Matches the local declarations in WorldStep.inc for the MSVC binding.
// Other native bindings submit the same plain snapshot through RncModWorld.
bool RncChapterModListening() { return active && !active->dispatching; }
void RncChapterModStep(unsigned ms, bool available, bool mission, int model,
                       float x, float y, float z, float vx, float vy, float vz) {
    if (RncChapterModListening())
        RncUpdateWorld(active->world, ms, available, mission, model, x, y, z, vx, vy, vz);
}

extern "C" void RncModTick() {
    RncCoreHit(9);
    if (!active || active->dispatching) return;
    active->dispatching = true;
    active->plugins.frame();
    active->dispatching = false;
    if (active->stopRequested) RncModStop();
}

extern "C" void RncModStop() {
    if (!active || changing) return;
    if (active->dispatching) {
        active->stopRequested = true;
        return;
    }
    Transition transition;
    active.reset();
}
