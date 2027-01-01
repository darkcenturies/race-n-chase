#define WIN32_LEAN_AND_MEAN
#include "../mods/RncPluginApi.h"

#include <windows.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

namespace fs = std::filesystem;
#define CHECK(test) do { if (!(test)) { std::cerr << "Failure at " << __LINE__ << '\n'; return 1; } } while (false)

struct Scratch {
    fs::path root;
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

int wmain(int argc, wchar_t** argv) {
    CHECK(argc == 2);
    auto dll = LoadLibraryW(argv[1]);
    CHECK(dll);
    auto query = reinterpret_cast<RncQueryPluginFn>(GetProcAddress(dll, "RncQueryPlugin"));
    CHECK(query && !query(RNC_PLUGIN_ABI + 1));
    auto plugin = query(RNC_PLUGIN_ABI);
    CHECK(plugin && plugin->version == RNC_PLUGIN_ABI && plugin->size >= sizeof(*plugin));
    auto root = fs::temp_directory_path() / (L"frames \u2603 " +
        std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(root));
    Scratch scratch{root};
    const auto path = root.u8string();
    RncSession session{};
    session.size = sizeof session;
    session.version = RNC_PLUGIN_ABI;
    session.profile = "test\nexample";
    session.user_root = path.c_str();
    session.logic_hz = 60;
    session.max_steps = 8;
    void* state = nullptr;
    CHECK(plugin->start(nullptr, &state) == 0);
    CHECK(plugin->start(&session, nullptr) == 0);
    for (uint32_t id = 1; id <= 5; ++id) {
        CHECK(plugin->game_mask & RNC_GAME_BIT(id));
        session.game_id = id;
        CHECK(plugin->start(&session, &state) == 1 && state);
        if (id == 1) {
            session.logic_steps = 0;
            plugin->frame(state, 0, 0.);
            session.logic_steps = 2;
            for (int i = 1; i <= 100; ++i) plugin->frame(state, i, i / 1000.);
            plugin->frame(state, 101, std::numeric_limits<double>::quiet_NaN());
            plugin->frame(state, 102, 0.);
        } else if (id == 2) {
            plugin->frame(state, 0, 0.);
            for (uint64_t i = 1; i <= (1u << 20) + 1; ++i) plugin->frame(state, i, .01);
        }
        plugin->stop(state);
        state = nullptr;
    }
    int files = 0;
    for (const auto& file : fs::directory_iterator(root / "reports")) {
        ++files;
        std::ifstream in(file.path(), std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        auto has = [&](const char* key) { return text.find(key) != std::string::npos; };
        CHECK(has("complete=1\n") && has("profile=test example\n"));
        CHECK(has("start_utc=") && has("stop_utc=") && has("session_wall_seconds="));
        if (has("game_id=1\n")) {
            CHECK(has("callbacks=103\n") && has("valid_intervals=100\n") && has("invalid_intervals=2\n"));
            CHECK(has("plugin_logic_steps=204\n") && has("callback_wall_seconds=5.050000\n"));
            CHECK(has("median_ms=50.500000\n") && has("p95_ms=95.000000\n") && has("p99_ms=99.000000\n"));
            CHECK(has("median_fps_from_interval=19.801980\n"));
        } else if (has("game_id=2\n")) {
            CHECK(has("valid_intervals=1048577\n") && has("percentile_intervals=1048576\n"));
            CHECK(has("median_fps_from_interval=100.000000\n"));
        } else {
            CHECK(has("callbacks=0\n") && has("median_ms=unavailable\n"));
        }
    }
    CHECK(files == 5);
    FreeLibrary(dll);
    return 0;
}
