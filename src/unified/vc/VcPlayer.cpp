#include "../RncPlayer.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#ifndef RNC_PLAYER_GAME
#define RNC_PLAYER_GAME 2
#endif

int RncVcMain(int argc, char **argv);
namespace fs = std::filesystem;
namespace {
const RncPlayerContext* active;
fs::path game, extras, user;
std::string saves;

// Keep reVC's normal working directory semantics for settings, stream caches
// and generated files. Only read operations may fall back to installed data.
fs::path readPath(const char* name) {
    fs::path file(name);
    if (file.is_absolute()) return file;
    std::error_code ec;
    const auto resolved = fs::absolute(file, ec).lexically_normal();
    if (ec || fs::is_regular_file(resolved, ec)) return file;
    const auto relative = resolved.lexically_relative(user);
    if (relative.empty() || *relative.begin() == "..") return file;
    if (fs::is_regular_file(extras / relative, ec)) return extras / relative;
    return game / relative;
}

int run(const RncPlayerContext* ctx) {
    if (!ctx || ctx->abi != RNC_PLAYER_ABI || ctx->size < sizeof(*ctx) || active ||
        !ctx->dataUtf8 || !ctx->userUtf8) return 1;
    std::error_code ec;
    const fs::path original = fs::current_path(ec);
    if (ec) return 1;
    try {
        game = fs::u8path(ctx->dataUtf8);
        extras = original / "gamefiles";
        user = fs::u8path(ctx->userUtf8);
        if (!game.is_absolute() || !user.is_absolute() || !fs::is_directory(game) ||
            !fs::is_directory(user) || !fs::is_directory(extras) ||
            fs::equivalent(game, user)) return 1;
        // Upstream stores complete save filenames in 260-byte buffers.
        saves = user.string();
        if (saves.size() > 210 || fs::path(saves) != user) return 1;
        for (const char* dir : {"audio", "data", "models", "text", "textures", "txd"})
            fs::create_directory(user / dir);
        fs::current_path(user);
    } catch (const std::exception&) {
        return 1;
    }
    active = ctx;
    char name[] =
#if RNC_PLAYER_GAME == 4
        "reLCS";
#else
        "reVC";
#endif
    char* args[] = {name, nullptr};
    int status = 1;
    try {
        status = RncVcMain(1, args);
    } catch (...) {
        // No C++ exception may cross the player boundary.
    }
    active = nullptr;
    fs::current_path(original, ec);
    return ec ? 1 : status;
}
}

extern "C" const wchar_t* RncVcReadPath(const char* name) {
    thread_local fs::path path;
    path = readPath(name);
    return path.c_str();
}

extern "C" const char* RncVcUtf8Path(const char* name) {
    thread_local std::string path;
    path = readPath(name).u8string();
    return path.c_str();
}

extern "C" FILE* RncVcOpen(const char* name, const char* mode) {
    if (!name || !mode) return nullptr;
    if (*mode != 'r' || std::strchr(mode, '+')) return std::fopen(name, mode);
    return _wfopen(RncVcReadPath(name), fs::path(mode).c_str());
}

extern "C" const char* RncVcUser() { return saves.c_str(); }
extern "C" void RncVcFrame() {
    if (active && active->onFrame) active->onFrame(active->opaque);
}
extern "C" __declspec(dllexport) const RncPlayer* RncQueryPlayer() {
    static const RncPlayer player{RNC_PLAYER_ABI, sizeof(RncPlayer), RNC_PLAYER_GAME, run};
    return &player;
}

#include "../WorldAdapter.inc"
