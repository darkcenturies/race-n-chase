#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rnc::stories {
struct Sector {
    uint32_t x, y, offset, size, dataSize;
};

struct Instance {
    uint16_t id, resource;
    uint8_t pass;
    bool hidden;
    std::array<float, 3> translation; // stored matrix, before runtime transforms
};

class World {
public:
    bool open(const std::filesystem::path& lvz, std::string& error);
    const std::vector<Sector>& sectors() const { return pages; }
    // Raw IMG read. Offsets in this payload include a separate 32-byte LVZ header.
    bool read(size_t index, std::vector<uint8_t>& out, std::string& error) const;
    bool instances(size_t index, std::vector<Instance>& out, std::string& error) const;

private:
    std::filesystem::path image;
    std::vector<Sector> pages;
    uint32_t resources{};
};
} // namespace rnc::stories
