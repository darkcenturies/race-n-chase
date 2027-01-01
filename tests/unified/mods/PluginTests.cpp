#include "PluginHost.h"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <iterator>

namespace fs = std::filesystem;
using rnc::unified::PluginHost;

#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

int wmain(int argc, wchar_t** argv) {
    CHECK(argc == 4);
    const fs::path good = argv[1], bad = argv[2];
    const auto root = fs::current_path() / (L"mod test \u0411 " + std::to_wstring(GetCurrentProcessId()));
    CHECK(fs::create_directory(root));
    const auto trace = root / "rnc-example.log";
    PluginHost host;
    host.frame();
    host.unload();
    CHECK(!host.load(good.filename(), RNC_GAME_III, root, root, ""));
    CHECK(!host.load(good, 0, root, root, ""));
    CHECK(!host.load(good, 99, root, root, ""));
    CHECK(!host.load(good, RNC_GAME_III, root, root / "absent", ""));
    const auto invalid = root / "invalid.AsI";
    std::ofstream(invalid, std::ios::binary) << "MZ";
    CHECK(!host.load(invalid, RNC_GAME_III, root, root, ""));
    CHECK(fs::remove(invalid));
    CHECK(!host.load(argv[3], RNC_GAME_III, root, root, ""));
    CHECK(host.error().find("RncQueryPlugin") != std::string::npos);
    CHECK(!GetEnvironmentVariableW(L"RNC_TEST_INCOMPATIBLE_STARTED", nullptr, 0));
    for (const auto* mode : {L"0", L"1", L"2", L"3", L"4"}) {
        CHECK(SetEnvironmentVariableW(L"RNC_TEST_INVALID", mode));
        CHECK(!host.load(bad, RNC_GAME_III, root, root, ""));
        CHECK(host.error() == (*mode == L'3' ? "Plugin does not support this game"
                                             : "Incompatible plugin API"));
        CHECK(!GetModuleHandleW(bad.c_str()));
    }
    CHECK(SetEnvironmentVariableW(L"RNC_TEST_INVALID", nullptr));
    CHECK(!fs::exists(trace));

    for (uint32_t id = RNC_GAME_III; id <= RNC_GAME_VCS; ++id) {
        CHECK(host.load(good, id, root, root, "Example Profile"));
        CHECK(host.error().empty());
        CHECK(!host.load(good, id, root, root, "Other"));
        host.frame();
        host.frame();
        host.unload();
        host.frame();
        host.unload();
        CHECK(!GetModuleHandleW(good.c_str()));
        // Existing file makes start fail. No stop call is legal in this case.
        CHECK(!host.load(good, id, root, root, "Other"));
        CHECK(host.error() == "Plugin rejected the session");
        CHECK(!GetModuleHandleW(good.c_str()));
        {
            std::ifstream in(trace, std::ios::binary);
            const std::string contents{std::istreambuf_iterator<char>(in), {}};
            CHECK(contents == "start " + std::to_string(id) + " Example Profile\nframe 0\nstop 2 " +
                              root.u8string() + "\n");
        }
        CHECK(fs::remove(trace));
    }
    {
        PluginHost scoped;
        CHECK(scoped.load(good, RNC_GAME_III, root, root, ""));
    }
    CHECK(!GetModuleHandleW(good.c_str()));
    {
        std::ifstream in(trace);
        std::string line;
        CHECK(std::getline(in, line) && std::getline(in, line) && line == "stop 0 " + root.u8string());
    }
    CHECK(fs::remove(trace));
    CHECK(fs::remove(root));
    return 0;
}
