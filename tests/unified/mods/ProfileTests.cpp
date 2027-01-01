#include "Profile.h"
#include "../RncWorldState.h"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace rnc::unified;

#define CHECK(x) do { if (!(x)) { std::cerr << "Failed: " #x << '\n'; return 1; } } while (false)

template <class F>
bool rejects(F fn) {
    try { fn(); }
    catch (const std::runtime_error&) { return true; }
    return false;
}

int wmain(int argc, wchar_t** argv) {
    CHECK(argc == 5);
    const auto root = fs::current_path() / (L"profiles test " + std::to_wstring(GetCurrentProcessId()));
    CHECK(fs::create_directory(root));
    auto base = readProfile(root, L"");
    CHECK(base.plugins.empty() && base.root.empty() && base.renderSettings.empty() &&
          !base.fpsLimit && !base.logicHz && !base.maxSteps &&
          !base.fpsPreset && base.fpsProvider.empty());
    CHECK(!fs::exists(root / "profiles"));

    const std::wstring name = L"Test \u0411";
    const auto dir = root / "profiles" / name;
    CHECK(fs::create_directories(dir / "mods"));
    auto profile = [&](const std::string& ini) {
        std::ofstream(dir / "profile.ini", std::ios::binary) << ini;
        return readProfile(root, name);
    };
    for (auto invalid : {L"..", L"a\\b", L"C:\\b", L"bad.", L"NUL", L"CON.txt", L"PRN", L"q:stream"})
        CHECK(rejects([&] { readProfile(root, invalid); }));
    for (auto invalid : {"[timing]\nfps_limit=-1", "[timing]\nfps_limit=10001",
                         "[timing]\nfps_limit=60ms", "[timing]\nfps_limit=0\nfps_limit=144",
                         "[timing]\nlogic_hz=1", "[timing]\nmax_steps=8",
                         "[timing]\nlogic_hz=10001\nmax_steps=1",
                         "[timing]\nlogic_hz=1\nmax_steps=101",
                         "[timing]\nlogic_hz=0\nmax_steps=0",
                         "[plugins]\nabsent.dll=1", "[plugins]\n../escape.dll=0",
                         "[plugins]\nC:/other.dll=0", "[plugins]\nwrong.exe=0",
                         "[plugins]\n../escape.asi=0", "[plugins]\nabsent.asi=1",
                         "[timing]\nfps_preset=5", "[timing]\nfps_preset=0",
                         "[plugins]\nf.dll=1\nF.DLL=0", "[plugins]\nplugin.dll=2",
                         "[render]\nfile=missing.ini", "[render]\nfile=../outside.ini",
                         "[typo]\nfps_limit=1", "[plugins]\na.dll=0\nA.dll=0"})
        CHECK(rejects([&] { profile(invalid); }));

    std::ofstream(dir / "render.ini") << "selected";
    fs::copy_file(argv[1], dir / "mods/one.dll");
    fs::copy_file(argv[2], dir / "mods/two.ASI");
    fs::copy_file(argv[3], dir / "mods/rejected.dll");
    fs::copy_file(argv[4], dir / "mods/Frame Presets.asi");
    const auto p = profile("\xef\xbb\xbf[Timing]\r\nfps_limit = 144\r\nlogic_hz=1000\nmax_steps=2\n"
                           "[render]\nFile=render.ini\n[plugins]\n; followed in order\n"
                           "mods/two.ASI=1\nabsent.asi=0\nmods/rejected.dll=0\nmods\\one.dll=1\n");
    CHECK(p.root == dir && p.name == fs::path(name).u8string());
    CHECK(p.plugins.size() == 2 && p.plugins[0].filename() == "two.ASI" &&
          p.plugins[1].filename() == "one.dll");
    CHECK(p.renderSettings == dir / "render.ini");
    CHECK(p.fpsLimit == 144 && p.logicHz == 1000 && p.maxSteps == 2);

    const auto log = root / "events.txt";
    auto events = [&] {
        std::ifstream in(log, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in), {}};
    };
    PluginSet set;
    const std::string enabled = "[plugins]\nmods/Frame Presets.asi=1\n[timing]\n";
    const std::string presets = enabled + "fps_provider=mods\\Frame Presets.asi\nfps_preset=";
    for (auto invalid : {"5", "1\nfps_limit=0", "0\nfps_preset=1", "1\nfps_provider=mods/Frame Presets.asi"})
        CHECK(rejects([&] { profile(presets + invalid); }));
    for (auto path : {"", "../Frame Presets.asi", "mods/../mods/Frame Presets.asi",
                      "C:/outside.asi", "/mods/Frame Presets.asi", "mods/absent.asi",
                      "mods/two.ASI", "render.ini", "mods/Frame Presets.asi:other.asi"})
        CHECK(rejects([&] { profile(enabled + "fps_preset=1\nfps_provider=" + path); }));
    CHECK(rejects([&] { profile(enabled + "fps_provider=mods/Frame Presets.asi"); }));
    CHECK(rejects([&] { profile(enabled + "fps_preset=1"); }));
    CHECK(rejects([&] { profile("[plugins]\nmods/Frame Presets.asi=0\n"
                                "[timing]\nfps_provider=mods/Frame Presets.asi\nfps_preset=1"); }));
    const auto wrongId = profile("[plugins]\nmods/rejected.dll=1\n"
                                 "[timing]\nfps_provider=mods/rejected.dll\nfps_preset=1");
    CHECK(rejects([&] { set.load(wrongId, 1, root, root); }));
    auto legacyOnly = profile(enabled);
    CHECK(rejects([&] { set.load(legacyOnly, 1, root, root); }));
    const unsigned rates[] = {0, 60, 90, 120, 144};
    for (size_t i = 0; i < std::size(rates); ++i) {
        const auto timed = profile(presets + std::to_string(i));
        for (auto id = 1u; id <= 5u; ++id) {
            set.load(timed, id, root, root);
            CHECK(set.empty() && set.fpsLimit() == rates[i]);
            CHECK(!GetModuleHandleW(L"Frame Presets.asi"));
            set.unload();
        }
    }
    const auto mixed = profile("[timing]\nfps_preset=4\nfps_provider=mods/Frame Presets.asi\n"
                               "logic_hz=1000\nmax_steps=2\n"
                               "[plugins]\nmods/two.ASI=1\nmods/Frame Presets.asi=1\n"
                               "[render]\nfile=render.ini");
    RncWorldState world{};
    world.size = sizeof(world);
    set.load(mixed, 1, root, root, false, &world);
    CHECK(set.fpsLimit() == 144);
    world.ticks = 1;
    world.flags = RNC_WORLD_PLAYER;
    set.frame();
    set.unload();
    CHECK(events() == "start2\nframe2\nplayer2\nstop2\n");
    CHECK(fs::remove(log));
    set.load(p, 2, root, root);
    CHECK(set.empty() && !fs::exists(log) && set.fpsLimit() == 144);
    CHECK(rejects([&] { set.load(p, 2, root, root, true); }));
    auto duplicate = p;
    duplicate.plugins.push_back(p.plugins[0]);
    CHECK(rejects([&] { set.load(duplicate, 1, root, root); }));
    CHECK(!fs::exists(log));

    auto broken = p;
    broken.plugins.push_back(dir / "mods/rejected.dll");
    CHECK(rejects([&] { set.load(broken, 1, root, root); }));
    CHECK(set.empty() && events() == "start2\nstart1\nstop1\nstop2\n");
    CHECK(fs::remove(log));

    set.load(p, 1, root, root);
    CHECK(!set.empty());
    set.frame();
    Sleep(12);
    set.frame();
    set.unload();
    set.frame();
    CHECK(set.empty() && events() == "start2\nstart1\nframe2\nframe1\nframe2\nframe1\nstop1\nstop2\n");
    CHECK(fs::remove(log));
    for (const auto& file : {"mods/one.dll", "mods/two.ASI", "mods/rejected.dll", "mods/Frame Presets.asi", "mods",
                             "profile.ini", "render.ini"})
        CHECK(fs::remove(dir / file));
    CHECK(fs::remove(dir));
    CHECK(fs::remove(dir.parent_path()));
    CHECK(fs::remove(root));
    return 0;
}
