#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace rnc::chapters {
enum class ScriptFormat { Classic, Extended, Stories };

class Missions {
public:
    using Bytes = std::span<const std::uint8_t>;
    static Missions open(const std::filesystem::path&, ScriptFormat);
    static Missions parse(std::vector<std::uint8_t>, ScriptFormat);
    std::size_t count() const { return offsets.size() - 1; }
    std::uint32_t largest() const { return maxSize; }
    std::uint32_t offset(std::size_t i) const { return offsets.at(i); }
    Bytes main() const { return Bytes(storage).subspan(prefix, offsets.front()); }
    Bytes mission(std::size_t i) const;
private:
    Missions() = default;
    std::uint32_t prefix = 0, maxSize = 0;
    std::vector<std::uint8_t> storage;
    std::vector<std::uint32_t> offsets;
};
}
