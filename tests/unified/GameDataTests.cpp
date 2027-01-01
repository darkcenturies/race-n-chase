#include "GameData.h"

#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace rnc::unified;

#ifdef RNC_DISCOVERY_TESTS
namespace rnc::unified {
fs::path discover(Game, const fs::path&, const wchar_t*);
}
#endif

namespace {
struct Scratch {
    fs::path root;
    Scratch()
    {
        root = fs::temp_directory_path() /
            ("rnc-game-data-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(root)) throw std::runtime_error("Cannot create isolated fixture");
    }
    ~Scratch()
    {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

void put(const fs::path& path, const std::string& data = "fixture")
{
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << data;
    out.close();
}

void expect(const fs::path& root, Game game, bool valid)
{
    const auto result = checkData(game, root);
    if (result.valid != valid || (!valid && result.reason.empty()))
        throw std::runtime_error("Unexpected result for " + root.string() + " (" +
                                 std::to_string(static_cast<int>(game)) + ") " + result.reason);
}

void only(const fs::path& root, Game expected)
{
    for (auto game : {Game::III, Game::VC, Game::SA, Game::LCS, Game::VCS})
        expect(root, game, game == expected);
}

std::string word(std::uint32_t value)
{
    return std::string(reinterpret_cast<const char*>(&value), 4);
}

std::string row(std::string name, std::uint32_t offset, std::uint32_t size)
{
    name.push_back('\0');
    name.resize(24, 'X');
    return word(offset) + word(size) + name;
}

void pcTests(const fs::path& root)
{
    put(root / "gta_sa.exe");
    expect(root, Game::SA, false);
    put(root / "data/main.scm");
    put(root / "data/default.ide");
    put(root / "data/handling.cfg");
    put(root / "data/gta3.dat", "# IPL DATA/MAPS/COMNTOP/COMNTOP.IPL\n");
    put(root / "data/maps/comntop/comntop.ipl");
    put(root / "anim/ped.ifp", "ANPK");
    put(root / "models/gta3.img", std::string(4096, '\0'));
    const auto dir = root / "models/gta3.dir";
    const auto iii = row("unused", 0, 0) + row("Kuruma.DFF", 0, 2);
    put(dir, iii);
    expect(root, Game::III, false);
    put(root / "data/gta3.dat", "\tIPL   DATA\\MAPS\\COMNtop\\COMNtop.IPL\r\n");
    only(root, Game::III);
#ifdef RNC_DISCOVERY_TESTS
    // Keep lookup deterministic even on machines with Steam already installed.
    const auto host = root.parent_path() / "new host";
    put(host / "race-n-chase.ini", "[Game]\nDataPath=" + (root / "gta3.exe").string() + "\n");
    if (discover(Game::III, host, L"iii") != root)
        throw std::runtime_error("Existing game path was not detected");
    const auto other = root.parent_path() / "second root";
    fs::copy(root, other, fs::copy_options::recursive);
    auto selection = host / "userfiles/iii/data-root.txt";
    put(selection, other.u8string() + "\n");
    if (discover(Game::III, host, L"iii") != other)
        throw std::runtime_error("Explicit selection lost precedence");
    put(selection, (other / "missing").u8string());
    if (discover(Game::III, host, L"iii") != root)
        throw std::runtime_error("Stale selection prevented detection");
#endif
    put(dir, iii + "x");
    expect(root, Game::III, false);
    put(dir, iii + row("other", 0xffffffff, 2));
    expect(root, Game::III, false);
    put(root / "data/gta_vc.dat", "IPL data/maps/oceandrv/oceandrv.ipl");
    put(root / "data/maps/oceandrv/oceandrv.ipl");
    put(dir, iii);
    only(root, Game::III);
    put(dir, row("vicechee.dff", 1, 1));
    only(root, Game::VC);
    put(root / "data/main.scm", "");
    expect(root, Game::VC, false);

    put(root / "data/script/main.scm");
    put(root / "data/gta.dat", "IPL data/maps/la/lan.ipl");
    put(root / "data/maps/la/lan.ipl");
    put(root / "anim/ped.ifp", "ANP3");
    const auto image = root / "models/gta3.img";
    expect(root, Game::SA, false);
    auto content = "VER2" + word(1) + row("androm.dff", 1, 1);
    content.resize(4096);
    put(image, content);
    only(root, Game::SA);
    put(image, content.substr(0, 2048));
    expect(root, Game::SA, false);
    put(image, "VER2" + word(0xffffffff));
    expect(root, Game::SA, false);
}

void openLcsTests(const fs::path& root)
{
    put(root / "data/main.scm");
    put(root / "data/default.ide");
    put(root / "data/handling.cfg");
    put(root / "data/weapon.dat");
    put(root / "data/maps/commer.ipl");
    put(root / "data/maps/fortstaunton.ide");
    put(root / "anim/ped.ifp", "ANPK");
    fs::create_directories(root / "AUDIO/MUSIC");
    const std::string manifest = "IDE Data/Maps/fortstaunton.ide\nIPL Data/Maps/commer.ipl\n";
    for (const auto* file : {"gta_lcs.dat", "gta3.dat", "gta_vc.dat"})
        put(root / "data" / file, manifest);
    const auto dir = root / "models/gta3.dir";
    const auto image = root / "models/gta3.img";
    const auto content = std::string(4096, '\0') + word(0x16) + word(4) + word(0) + word(0);
    put(image, content);
    const auto rows = row("kuruma.dff", 0, 1) + row("last.txd", 2, 1);
    put(dir, rows);
    expect(root, Game::LCS, false);
    put(dir, rows + row("toni_a1.dff", 1, 1));
    only(root, Game::LCS);
    put(image, content.substr(0, content.size() - 1));
    expect(root, Game::LCS, false);
    put(image, content);
    put(root / "SYSTEM.CNF", "Unrecognized disc");
    expect(root, Game::LCS, false);
}

void discTests(const fs::path& root)
{
    put(root / "disc.iso");
    expect(root, Game::LCS, false);
    put(root / "DATA/MAIN.SCM");
    put(root / "MAIN.SCM");
    put(root / "SLUS_214.23", "\177ELF");
    put(root / "SLUS_215.90", "\177ELF");
    put(root / "SYSTEM.CNF", "BOOT2 = cdrom0:\\SLUS_214.23;1\r\n");
    expect(root, Game::LCS, false);
    fs::create_directories(root / "AUDIO/MUSIC");
    only(root, Game::LCS);
    put(root / "SYSTEM.CNF", "BOOT2=cdrom0:\\SLUS_215.90;1\r\n");
    only(root, Game::VCS);
    put(root / "MAIN.SCM", "");
    expect(root, Game::VCS, false);
    put(root / "MAIN.SCM");
    put(root / "SLUS_215.90", "unrelated");
    expect(root, Game::VCS, false);
}
} // namespace

int main(int argc, char** argv)
{
    try {
        Scratch scratch;
        expect(scratch.root / "missing", Game::III, false);
        pcTests(scratch.root / "PC");
        discTests(scratch.root / "PS2");
        openLcsTests(scratch.root / "OpenLCS");
        // Optional read-only check against an installed Steam library.
        if (argc >= 2) {
            const fs::path common = argv[1];
            only(common / "Grand Theft Auto 3", Game::III);
            only(common / "Grand Theft Auto Vice City", Game::VC);
            only(common / "Grand Theft Auto San Andreas", Game::SA);
        }
        if (argc >= 3) only(argv[2], Game::LCS);
        std::cout << "Game data checks passed.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
