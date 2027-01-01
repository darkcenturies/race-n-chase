#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rnc::chapters {
struct SectorGrid {
    float left{}, bottom{}, width{}, height{};
    float x(unsigned column, unsigned row) const {
        return left + (float(column) + ((row & 1u) ? 0.f : .5f))*width;
    }
    float y(unsigned row) const { return bottom + (float(row) + .5f)*height; }
};
struct Chapter {
    uint32_t id;
    std::wstring key, label;
    std::filesystem::path data;
    std::string reason;
    std::wstring format, profile;
    float spinRate;
    struct Explore {
        bool enabled{};
        float x{}, y{}, z{}, yaw{}, speed{}, sprint{}, eye{}, radius{}, turn{};
        float bodyRadius{}, bodyHeight{}, stepHeight{}, slope{}, spawnRange{};
        float refresh{}, nearby{}, margin{}, ambient{}, fog{};
        unsigned hour{}, width{}, height{};
    } explore;
    SectorGrid grid;
    std::filesystem::path manifest;
    std::vector<std::filesystem::path> volumes;
};

struct Catalog {
    std::filesystem::path install;
    std::vector<Chapter> available, missing;
};

struct Mount {
    Chapter chapter;
    std::filesystem::path data, saves, settings, script;

    // Resolve an existing, ordinary file within the selected content tree.
    std::filesystem::path asset(const std::filesystem::path& relative) const;
};

// Read chapters.json and validate local data. Neither call writes to disk.
// mount revalidates the selection. A manual selection can supply missing data.
Catalog readCatalog(const std::filesystem::path& install);
Mount mount(const Catalog& catalog, const std::wstring& key,
            const std::filesystem::path& explicitData = {});
} // namespace rnc::chapters
