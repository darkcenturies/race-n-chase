#include "PluginHost.h"
#include "PluginImage.h"

namespace rnc::unified {
namespace fs = std::filesystem;

static bool absolutePath(const fs::path& path) {
    return path.is_absolute() && path.native().find(L'\0') == std::wstring::npos;
}

bool PluginHost::load(const fs::path& dll, uint32_t gameId, const fs::path& dataRoot,
                      const fs::path& userRoot, const std::string& profile,
                      const fs::path& profileRoot, const fs::path& renderSettings,
                      uint32_t fpsLimit, uint32_t logicHz, uint32_t maxSteps,
                      const RncWorldState* world) {
    unsupported_ = false;
    auto fail = [&](const char* reason) {
        error_ = reason;
        return false;
    };
    if (library_) return fail("Plugin already active");
    if (gameId < RNC_GAME_III || gameId > RNC_GAME_VCS)
        return fail("Unknown game");
    std::error_code ec;
    if (!absolutePath(dll) || !isPluginPath(dll) ||
        !fs::is_regular_file(dll, ec))
        return fail("Expected an absolute path to a .dll or .asi plugin");
    if (!absolutePath(dataRoot) || !fs::is_directory(dataRoot, ec) ||
        !absolutePath(userRoot) || !fs::is_directory(userRoot, ec))
        return fail("Expected absolute paths to existing game and user directories");
    if (profile.find('\0') != std::string::npos)
        return fail("Invalid profile");

    try {
        data_ = dataRoot.u8string();
        user_ = userRoot.u8string();
        profileRoot_ = profileRoot.u8string();
        renderSettings_ = renderSettings.u8string();
    } catch (const std::system_error&) {
        return fail("Invalid UTF-8 directory name");
    }
    profile_ = profile;
    session_ = {sizeof(RncSession), RNC_PLUGIN_ABI, gameId,
                data_.c_str(), user_.c_str(), profile_.c_str(),
                profileRoot_.c_str(), renderSettings_.c_str(), fpsLimit,
                logicHz, maxSteps, 0, 0., world};

    detail::Library library(nullptr, FreeLibrary);
    try {
        library = detail::loadChecked(dll, {"RncQueryPlugin"});
    } catch (const std::runtime_error& e) {
        return fail(e.what());
    }
    const auto query = reinterpret_cast<RncQueryPluginFn>(
        GetProcAddress(library.get(), "RncQueryPlugin"));
    if (!query) return fail("Missing RncQueryPlugin export");
    const auto* plugin = query(RNC_PLUGIN_ABI);
    if (!plugin || plugin->size < sizeof(RncPlugin) || plugin->version != RNC_PLUGIN_ABI ||
        !plugin->start || !plugin->stop)
        return fail("Incompatible plugin API");
    if (!(plugin->game_mask & RNC_GAME_BIT(gameId))) {
        unsupported_ = true;
        return fail("Plugin does not support this game");
    }

    void* state = nullptr;
    if (plugin->start(&session_, &state) != 1)
        return fail("Plugin rejected the session");
    library_ = library.release();
    plugin_ = plugin;
    state_ = state;
    index_ = 0;
    clock_ = {};
    error_.clear();
    return true;
}

void PluginHost::frame() {
    if (!plugin_ || !plugin_->frame) return;
    const auto now = Clock::now();
    const double seconds = index_ ? std::chrono::duration<double>(now - previous_).count() : 0.;
    previous_ = now;
    const auto step = clock_.advance(seconds, session_.logic_hz, session_.max_steps);
    session_.logic_steps = step.count;
    session_.logic_fraction = step.fraction;
    plugin_->frame(state_, index_++, seconds);
}

void PluginHost::unload() {
    if (!library_) return;
    plugin_->stop(state_);
    state_ = nullptr;
    plugin_ = nullptr;
    FreeLibrary(static_cast<HMODULE>(library_));
    library_ = nullptr;
}

} // namespace rnc::unified
