#pragma once
#include "RncPluginApi.h"
#include "../timing/Clock.h"
#include <chrono>
#include <filesystem>
#include <string>

namespace rnc::unified {

inline bool isPluginPath(const std::filesystem::path& path) {
    const auto extension = path.extension();
    return !_wcsicmp(extension.c_str(), L".dll") || !_wcsicmp(extension.c_str(), L".asi");
}

// One explicitly selected, trusted DLL or ASI per instance. Use on the engine thread
// and unload before tearing down engine services. No module discovery.
class PluginHost {
public:
    PluginHost() = default;
    PluginHost(const PluginHost&) = delete;
    PluginHost& operator=(const PluginHost&) = delete;
    ~PluginHost() { unload(); }

    bool load(const std::filesystem::path& dll, uint32_t gameId,
              const std::filesystem::path& dataRoot,
              const std::filesystem::path& userRoot, const std::string& profile,
              const std::filesystem::path& profileRoot = {},
              const std::filesystem::path& renderSettings = {}, uint32_t fpsLimit = 0,
              uint32_t logicHz = 0, uint32_t maxSteps = 0,
              const RncWorldState* world = nullptr);
    const std::string& error() const { return error_; }
    bool unsupported() const { return unsupported_; }
    void frame();
    void unload();

private:
    using Clock = std::chrono::steady_clock;
    void* library_ = nullptr;
    const RncPlugin* plugin_ = nullptr;
    void* state_ = nullptr;
    RncSession session_{};
    std::string data_, user_, profile_, profileRoot_, renderSettings_, error_;
    bool unsupported_ = false;
    uint64_t index_ = 0;
    Clock::time_point previous_{};
    rnc::timing::Clock clock_;
};

} // namespace rnc::unified
