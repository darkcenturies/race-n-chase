#include "content/Placements.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace rnc::chapters;
#define CHECK(x) if (!(x)) throw std::runtime_error(#x)

namespace {
struct Fixture {
    fs::path root = fs::temp_directory_path() /
        ("placement-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Fixture() { CHECK(fs::create_directory(root)); }
    ~Fixture() { std::error_code ec; fs::remove_all(root, ec); }
};

void fixtures() {
    Fixture f;
    Mount m{};
    m.data = f.root;
    m.chapter.format = L"iii-pc";
    auto dat = f.root / "map.dat";
    auto ipl = f.root / "map.ipl";
    std::ofstream(dat) << "IDE missing.ide\n# IPL disabled.ipl\nIPL\tmap.ipl # comment\n"
                          "ipl zone.ipl\nEXIT\nIPL missing.ipl\n";
    std::ofstream(f.root / "zone.ipl") << "zone\n123, map, 0\nend\n";
    std::ofstream(ipl) << "INST\n24, shop, -1.5, 2e1, +5, 1,1,1,0,0,0,1\nend\n"
                          "cull\n999, 9\nend\ninst\n8 road 4 5 6 1 1 1 0 0 0 1\nEND\n";
    auto entries = readPlacements(m, "map.dat");
    CHECK(entries.size() == 2 && entries[0].model == 24 && entries[1].model == 8);
    CHECK((entries[0].position == std::array<float, 3>{-1.5f,20.f,5.f}));
    CHECK(entries.front().hasRotation && entries.front().rotation[3] == 1.f);
    CHECK(entries.front().scale[1] == 1.f);
    const auto rejects = [&] {
        try { readPlacements(m, "map.dat"); } catch (const std::runtime_error&) { return true; }
        return false;
    };
    for (auto line : {"bnry", "inst\n1,name,2\nend", "inst\n2,x,nan,3,4,1,1,1,0,0,0,1\nend",
                      "inst\n4,x,1,2,3,1,1,1,0,0,0,1\n", "inst\n-1,x,1,2,3,1,1,1,0,0,0,1\nend"}) {
        std::ofstream(ipl) << line;
        CHECK(rejects());
    }
    for (auto format : {L"vc-pc", L"lcs-pc", L"sa-pc"}) {
        m.chapter.format = format;
        std::ofstream(ipl) << "inst\n24, shop, 99, -1.5, 2e1, 5, "
                           << (m.chapter.format == L"sa-pc" ? "0,0,0,1,-1" : "1,1,1,0,0,0,1") << "\nend\n";
        auto next = readPlacements(m, "map.dat");
        CHECK(next.size() == 1 && next.front().position == entries[0].position);
    }
    std::ofstream(dat) << "IPL ../outside.ipl\n";
    CHECK(rejects());
}
}

int wmain(int argc, wchar_t** argv) try {
    CHECK(argc >= 2);
    fixtures();
    auto catalog = readCatalog(argv[1]);
    unsigned tested = 0;
    for (const auto& c : catalog.available) {
        const auto m = mount(catalog, c.key);
        const char* file = c.format == L"iii-pc" ? "data/gta3.dat" :
                           c.format == L"vc-pc" ? "data/gta_vc.dat" :
                           c.format == L"lcs-pc" ? "data/gta_lcs.dat" :
                           c.format == L"sa-pc" ? "data/gta.dat" : nullptr;
        if (!file) continue;
        auto rows = readPlacements(m, file);
        CHECK(!rows.empty());
        std::wcout << c.key << L" text instances: " << rows.size() << L"\n";
        ++tested;
    }
    if (argc == 3 && std::wstring(argv[2]) == L"--require-installed") CHECK(tested == 4);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 1;
}
