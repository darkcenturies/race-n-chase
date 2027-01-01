#include "ModCore.h"
#include "../../src/unified/WorldFeed.h"
#include "../../src/unified/mods/RncPluginApi.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;
using rnc::chapters::startMods;
extern bool RncChapterModListening();
extern void RncChapterModStep(unsigned, bool, bool, int, float, float, float, float, float, float);

#define CHECK(test) do { if (!(test)) throw std::runtime_error(#test); } while (0)

namespace {
struct Fixture {
    fs::path root = fs::temp_directory_path() /
        (L"chapter mod \u0411 " + std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() { CHECK(fs::create_directory(root)); }
    ~Fixture() {
        RncModStop();
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

template<class F> void reject(F fn) {
    try { fn(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Expected rejection");
}

std::string report(const fs::path& user) {
    fs::directory_iterator item(user / "reports");
    CHECK(item != fs::directory_iterator{});
    std::ifstream in(item->path(), std::ios::binary);
    CHECK(++item == fs::directory_iterator{});
    return std::string(std::istreambuf_iterator<char>(in), {});
}
}

int wmain(int argc, wchar_t** argv) try {
    CHECK(argc == 2);
    Fixture fixture;
    const auto& root = fixture.root;
    const auto data = root / "data";
    CHECK(fs::create_directory(data));
    CHECK(!startMods(root, RNC_GAME_III, data, root, L""));
    CHECK(!RncChapterModListening() && !fs::exists(root / "profiles"));
    RncModTick();
    RncModStop();
    const auto directory = root / "profiles/World report";
    CHECK(fs::create_directories(directory / "mods"));
    auto configure = [&](const char* ini) {
        CHECK(std::ofstream(directory / "profile.ini", std::ios::binary) << ini);
    };
    fs::copy_file(argv[1], directory / "mods/FrameReport.dll");
    configure("[plugins]\nmods/FrameReport.dll=0\nmissing.asi=0\n");
    CHECK(!startMods(root, RNC_GAME_VC, data, root, L"World report"));
    CHECK(!fs::exists(root / "reports"));
    reject([&]{ startMods(root, RNC_GAME_III, data, root, L"../World report"); });
    configure("[plugins]\nmods/FrameReport.dll=1\nmissing.asi=1\n");
    reject([&]{ startMods(root, RNC_GAME_III, data, root, L"World report"); });
    CHECK(!RncChapterModListening() && !fs::exists(root / "reports"));

    configure("[plugins]\nmods/FrameReport.dll=1\n[timing]\nlogic_hz=30\nmax_steps=2\n");
    for (auto id : {RNC_GAME_III, RNC_GAME_VC, RNC_GAME_SA, RNC_GAME_LCS}) {
        const auto user = root / std::to_wstring(id);
        CHECK(fs::create_directory(user));
        CHECK(startMods(root, id, data, user, L"World report"));
        CHECK(RncChapterModListening());
        reject([&]{ startMods(root, id, data, user, L"World report"); });
        RncWorldState snapshot{};
        snapshot.size = sizeof(snapshot);
        for (auto n : {1u, 2u}) {
            if (id == RNC_GAME_III) {
                RncChapterModStep(n, true, true, 123, 1,2,3, 4,5,6);
            } else {
                RncUpdateWorld(snapshot, n, true, true, 123, 1,2,3, 4,5,6);
                RncModWorld(&snapshot);
            }
            RncModTick();
        }
        snapshot = {};
        RncModWorld(&snapshot);
        RncModWorld(nullptr);
        RncModStop();
        RncModStop();
        RncModTick();
        CHECK(!RncChapterModListening());
        auto text = report(user);
        CHECK(text.find("game_id=" + std::to_string(id) + "\n") != text.npos);
        for (auto token : {"profile=World report", "plugin_logic_hz=30", "callbacks=2",
                           "world_ticks=2", "vehicle_ticks=2", "mission_ticks=2",
                           "player_seen=1", "complete=1"})
            CHECK(text.find(std::string("\n") + token + "\n") != text.npos);
    }
    const auto user = root / "empty";
    CHECK(fs::create_directory(user));
    CHECK(startMods(root, RNC_GAME_III, data, user, L"World report"));
    RncModStop();
    const auto empty = report(user);
    CHECK(empty.find("\ncallbacks=0\n") != empty.npos && empty.find("\nworld_ticks=0\n") != empty.npos);
    CHECK(fs::is_empty(data));
    return 0;
} catch (const std::exception& e) {
    std::cerr << "Mod core test: " << e.what() << '\n';
    return 1;
}
