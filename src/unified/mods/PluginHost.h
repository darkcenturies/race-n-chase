#pragma once
#include "RncPluginApi.h"
#include <chrono>
#include <filesystem>
#include <string>

namespace rnc::unified {

// One explicitly selected, trusted DLL per instance. Use on the engine thread
// and unload before tearing down engine services. No module discovery.
class PluginHost {
public:
    PluginHost() = default;
    PluginHost(const PluginHost&) = delete;
    PluginHost& operator=(const PluginHost&) = delete;
    ~PluginHost() { unload(); }

    bool load(const std::filesystem::path& dll, uint32_t gameId,
              const std::filesystem::path& dataRoot,
              const std::filesystem::path& userRoot, const std::string& profile);
    const std::string& error() const { return error_; }
    void frame();
    void unload();

private:
    using Clock = std::chrono::steady_clock;
    void* library_ = nullptr;
    const RncPlugin* plugin_ = nullptr;
    void* state_ = nullptr;
    RncSession session_{};
    std::string data_, user_, profile_, error_;
    uint64_t index_ = 0;
    Clock::time_point previous_{};
};

} // namespace rnc::unified
