#pragma once
#include "PluginHost.h"
#include <memory>
#include <vector>

namespace rnc::unified {

struct Profile {
    std::string name = "classic";
    std::filesystem::path root;
    std::vector<std::filesystem::path> plugins;
    std::filesystem::path renderSettings;
    uint32_t fpsLimit = 0;
    uint32_t logicHz = 0;
    uint32_t maxSteps = 0;
};

// Empty selection is the unmodified base. No INI or DLL scan takes place.
// Invalid explicit selections fail before plugin code is called.
Profile readProfile(const std::filesystem::path& install, const std::wstring& name);

class PluginSet {
public:
    PluginSet() = default;
    PluginSet(const PluginSet&) = delete;
    PluginSet& operator=(const PluginSet&) = delete;
    ~PluginSet() { unload(); }

    // Reject unsupported game masks for an explicit plugin. A multi-game
    // profile instead skips those entries without calling start.
    void load(const Profile& profile, uint32_t gameId, const std::filesystem::path& data,
              const std::filesystem::path& user, bool strict = false);
    bool empty() const { return plugins_.empty(); }
    void frame();
    void unload();

private:
    std::vector<std::unique_ptr<PluginHost>> plugins_;
};

} // namespace rnc::unified
