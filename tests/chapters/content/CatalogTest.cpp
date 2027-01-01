#include "content/Catalog.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace rnc::chapters;

#define CHECK(x) if (!(x)) throw std::runtime_error(#x)
template<class F> void reject(F fn) {
    try { fn(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Expected rejection");
}

struct Fixture {
    fs::path root = fs::temp_directory_path() /
        ("chapter-content-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() { CHECK(fs::create_directory(root)); }
    ~Fixture() { std::error_code ec; fs::remove_all(root, ec); }
};

void put(const fs::path& path, const std::string& value) {
    fs::create_directories(path.parent_path());
    CHECK(std::ofstream(path, std::ios::binary) << value);
}

void fixtures() {
    Fixture f;
    const auto install = f.root / L"Test \u0411";
    const auto data = f.root / "Test Disc";
    const auto file = install / "chapters.json";
    const std::string record = R"({"id":9,"key":"sample","label":"Test","format":"vcs-disc","spinRate":-0.8,"folders":[],"previousKey":"old"})";
    auto manifest = [&](std::string value) {
        put(file, R"({"version":1,"previous":["Previous"],"chapters":[)" + value + "]}");
        return readCatalog(install);
    };
    auto volumes = [&](const std::string& names) {
        return manifest(record.substr(0,record.size()-1)+R"(,"volumes":[)"+names+"]}");
    };
    CHECK(volumes(R"("city.LVZ")").missing.front().volumes.size() == 1);
    reject([&]{ volumes(R"("../city.LVZ")"); });
    reject([&]{ volumes(R"("city.EXE")"); });
    reject([&]{ volumes(R"("city.LVZ","city.LVZ")"); });
    const SectorGrid grid{-20.f,-30.f,10.f,12.f};
    CHECK(grid.x(1,0) == -5.f && grid.x(1,1) == -10.f && grid.y(1) == -12.f);
    auto missing = manifest(record);
    CHECK(missing.available.empty() && missing.missing.size() == 1);
    CHECK(!missing.missing.front().reason.empty());
    reject([&]{ mount(missing, L"sample"); });
    reject([&]{ mount(missing, L"unknown"); });
    reject([&]{ manifest(record + "," + record); });
    for (auto bad : {"../escape", "con", "bad:name", "x/y", "x."}) {
        auto r = record;
        reject([&]{ manifest(r.replace(r.find("sample"), 6, bad)); });
    }
    put(data / "SYSTEM.CNF", "BOOT2 = cdrom0:\\SLUS_215.90;1");
    put(data / "SLUS_215.90", "\177ELF");
    put(data / "MAIN.SCM", "fixture");
    fs::create_directories(data / "AUDIO/MUSIC");
    const auto manual = mount(missing, L"sample", data);
    CHECK(manual.data == data && manual.chapter.reason.empty() && manual.script == data / "MAIN.SCM");
    auto overlap = missing;
    overlap.install = data;
    reject([&]{ mount(overlap, L"sample", data); });
    CHECK(!fs::exists(install / "userfiles"));
    for (const auto& bad : {"../chapters.json", "/MAIN.SCM", "C:/file", "MAIN.SCM:a", "NUL", "AUDIO", "missing"})
        reject([&]{ manual.asset(bad); });
    put(f.root / "Previous/userfiles/old/data-root.txt", data.u8string());
    auto found = manifest(record);
    CHECK(found.available.size() == 1 && found.missing.empty());
    const auto saved = mount(found, L"sample");
    CHECK(saved.data == data && saved.chapter.spinRate == -0.8f);
    CHECK(saved.saves == install / "userfiles/sample/saves");
    CHECK(saved.settings == install / "userfiles/sample/settings");
    CHECK(!fs::exists(install / "userfiles"));
    put(data / "MAIN.SCM", "");
    reject([&]{ mount(found, L"sample"); });
    CHECK(readCatalog(install).missing.at(0).reason.find("MAIN.SCM") != std::string::npos);
}

int wmain(int argc, wchar_t** argv) try {
    CHECK(argc >= 2);
    fixtures();
    auto catalog = readCatalog(argv[1]);
    CHECK(catalog.available.size() + catalog.missing.size() == 5);
    std::set<fs::path> isolated;
    for (const auto& c : catalog.available) {
        auto m = mount(catalog, c.key);
        CHECK(fs::file_size(m.script) > 0);
        CHECK(isolated.insert(m.saves).second && isolated.insert(m.settings).second);
        if (c.key == L"iii") CHECK(c.profile == L"Clean re3");
        std::wcout << c.key << L" " << c.format << L" " << m.script << L"\n";
    }
    for (const auto& c : catalog.missing)
        std::cerr << "Missing: " << c.reason << "\n";
    if (argc == 3 && std::wstring(argv[2]) == L"--require-installed") CHECK(catalog.available.size() == 5);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
}
