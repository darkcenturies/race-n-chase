#pragma once
#include <cstdint>
#include <cstring>
namespace gta2k_save {
constexpr std::uint32_t ClassicStatsSize = 420;
inline bool ValidStatsSize(std::uint32_t size) {
    return size == ClassicStatsSize || size == ClassicStatsSize + 4;
}
// Validate before touching any live statistic. Old saves have no tyre counter;
// Extended saves append it after the unchanged classic prefix.
template<class Tyres, class... Fields>
bool ReadStats(const std::uint8_t* data, std::uint32_t size, Tyres& tyres, Fields&... fields) {
    constexpr std::uint32_t prefix = (sizeof(Fields) + ...);
    static_assert(prefix == ClassicStatsSize, "Pinned classic stats layout changed");
    static_assert(sizeof(Tyres) == 4, "Pinned tyre counter layout changed");
    if (!data || !ValidStatsSize(size)) return false;
    const auto read = [&](auto& field) {
        std::memcpy(&field, data, sizeof(field)); data += sizeof(field);
    };
    (read(fields), ...);
    tyres = 0;
    if (size > prefix) read(tyres);
    return true;
}
}
