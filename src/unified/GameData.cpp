#include "GameData.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string_view>

namespace rnc::unified {
namespace {
namespace fs = std::filesystem;

std::uintmax_t sizeOfFile(const fs::path& path)
{
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return 0;
    const auto size = fs::file_size(path, ec);
    return ec ? 0 : size;
}

bool startsWith(const fs::path& path, std::string_view magic)
{
    char header[4];
    return magic.size() == sizeof header && sizeOfFile(path) >= sizeof header &&
           std::ifstream(path, std::ios::binary).read(header, sizeof header) &&
           std::string_view(header, sizeof header) == magic;
}

// Only inspect known directives. Never follow paths supplied by a manifest.
bool hasDirective(const fs::path& path, const char* key, const char* value)
{
    if (sizeOfFile(path) > 1024 * 1024) return false;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        const auto comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (auto& ch : line) {
            if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
            if (ch == '\\') ch = '/';
            if (ch == '=') ch = ' ';
        }
        std::istringstream tokens(line);
        std::string name, arg;
        if (tokens >> name >> arg && name == key && arg == value) return true;
    }
    return false;
}

Detection checkStories(const fs::path& root, bool lcs)
{
    // Polarrrris reLCS / reVCS package/windows/play.cpp passes the extracted
    // data directory via LCS_DATA / VCS_DATA. The script locations differ.
    const char* id = lcs ? "SLUS_214.23" : "SLUS_215.90";
    const char* script = lcs ? "DATA/MAIN.SCM" : "MAIN.SCM";
    const auto config = root / "SYSTEM.CNF";
    if (!sizeOfFile(config))
        return {false, "Select the extracted US disc folder containing SYSTEM.CNF."};
    if (!hasDirective(config, "boot2", lcs ? "cdrom0:/slus_214.23" : "cdrom0:/slus_215.90") ||
        !startsWith(root / id, "\177ELF"))
        return {false, std::string("Expected US PS2 disc with boot program ") + id};
    if (!sizeOfFile(root / script)) return {false, std::string("Missing or empty ") + script};
    std::error_code ec;
    if (!fs::is_directory(root / "AUDIO/MUSIC", ec)) return {false, "Missing AUDIO/MUSIC directory."};
    return {true, {}};
}

struct PcLayout {
    const char* manifest;
    const char* placement;
    const char* model;
    bool sa;
    bool openLcs = false;
};

// OpenLCS may omit sector padding after the final texture dictionary. Check
// the RenderWare chunk ends exactly at EOF before allowing a partial sector.
bool completeTextureTail(const fs::path& image, std::uintmax_t bytes,
                         std::uint32_t offset, std::uint32_t sectors)
{
    const auto start = std::uintmax_t(offset) * 2048;
    if (start >= bytes || bytes - start < 12 ||
        (bytes - start + 2047) / 2048 != sectors) return false;
    std::ifstream in(image, std::ios::binary);
    std::uint32_t header[3];
    return in.seekg(static_cast<std::streamoff>(start)) &&
           in.read(reinterpret_cast<char*>(header), sizeof header) &&
           header[0] == 0x16 && header[1] == bytes - start - 12;
}

Detection checkArchive(const fs::path& root, const PcLayout& layout)
{
    const auto image = root / "models/gta3.img";
    const auto index = layout.sa ? image : root / "models/gta3.dir";
    const auto imageBytes = sizeOfFile(image);
    const auto sectors = imageBytes / 2048;
    if (!sectors || !std::ifstream(image, std::ios::binary))
        return {false, "Missing or unreadable models/gta3.img."};

    // Classic PC III/VC have a separate DIR. SA stores its directory
    // immediately after the VER2 header. Both use little-endian 32-byte rows.
    std::ifstream in(index, std::ios::binary);
    const auto bytes = sizeOfFile(index);
    std::uintmax_t entries = bytes / 32;
    if (layout.sa) {
        char magic[4];
        std::uint32_t count;
        if (!in.read(magic, 4) || std::string_view(magic, 4) != "VER2" ||
            !in.read(reinterpret_cast<char*>(&count), 4) || count > (bytes - 8) / 32)
            return {false, "Invalid San Andreas models/gta3.img header."};
        entries = count;
    } else if (!in || !bytes || bytes % 32) {
        return {false, "Missing or malformed models/gta3.dir."};
    }
    if (!entries || entries > 1'000'000) return {false, "Invalid model directory size."};
    bool found = false;
    for (std::uintmax_t i = 0; i < entries; ++i) {
        std::uint32_t offset, size;
        char name[24];
        if (!in.read(reinterpret_cast<char*>(&offset), 4) ||
            !in.read(reinterpret_cast<char*>(&size), 4) || !in.read(name, sizeof name))
            return {false, "Truncated model directory."};
        if (layout.sa) size &= 0xffff;
        if (!size) continue; // Stock III includes empty placeholders.
        if (((offset >= sectors || size > sectors - offset) &&
             !(layout.openLcs && completeTextureTail(image, imageBytes, offset, size))) ||
            (layout.sa && offset < (8 + entries * 32 + 2047) / 2048))
            return {false, "Model entry outside models/gta3.img data."};
        // Some stock DIR entries contain garbage after their terminating NUL.
        for (auto& ch : name)
            if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
        const auto end = std::find(name, name + sizeof name, '\0');
        if (std::string_view(name, end - name) == layout.model) found = true;
    }
    if (!found) return {false, std::string("Expected original model in gta3.img: ") + layout.model};
    return {true, {}};
}

Detection checkPc(const fs::path& root, const PcLayout& layout)
{
    const char* script = layout.sa ? "data/script/main.scm" : "data/main.scm";
    for (const char* file : {layout.manifest, script, "data/default.ide", "data/handling.cfg", layout.placement})
        if (!sizeOfFile(root / file)) return {false, std::string("Missing or empty ") + file};
    if (!hasDirective(root / layout.manifest, "ipl", layout.placement))
        return {false, std::string("Map does not reference ") + layout.placement};
    if (!startsWith(root / "anim/ped.ifp", layout.sa ? "ANP3" : "ANPK"))
        return {false, "Missing or incompatible anim/ped.ifp."};
    return checkArchive(root, layout);
}
} // namespace

bool isOpenLcsData(const std::filesystem::path& root)
{
    std::error_code ec;
    if (fs::exists(root / "SYSTEM.CNF", ec) || ec) return false;
    const PcLayout layout{"data/gta_lcs.dat", "data/maps/commer.ipl", "toni_a1.dff", false, true};
    return sizeOfFile(root / "data/maps/fortstaunton.ide") &&
           sizeOfFile(root / "data/weapon.dat") &&
           fs::is_directory(root / "AUDIO/MUSIC", ec) &&
           hasDirective(root / layout.manifest, "ide", "data/maps/fortstaunton.ide") &&
           checkPc(root, layout).valid;
}

Detection checkData(Game game, const std::filesystem::path& root)
{
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return {false, "Select an existing game data directory."};
    switch (game) {
    case Game::III: return checkPc(root, {"data/gta3.dat", "data/maps/comntop/comntop.ipl", "kuruma.dff", false});
    case Game::VC:  return checkPc(root, {"data/gta_vc.dat", "data/maps/oceandrv/oceandrv.ipl", "vicechee.dff", false});
    case Game::SA:  return checkPc(root, {"data/gta.dat", "data/maps/la/lan.ipl", "androm.dff", true});
    case Game::LCS:
        if (isOpenLcsData(root)) return {true, {}};
        if (!fs::exists(root / "SYSTEM.CNF", ec))
            return {false, "Select a complete OpenLCS data folder or extracted US PS2 disc folder."};
        return checkStories(root, true);
    case Game::VCS: return checkStories(root, false);
    }
    return {false, "Unknown game."};
}

} // namespace rnc::unified
