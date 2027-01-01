#include "World.h"

#include <zlib.h>
#include <cmath>
#include <cstring>
#include <fstream>

namespace rnc::stories {
namespace {
// US PS2 world stream, interpreted from Polarrrris/reVCS v1.0:
// src/renderer/worldstream.h, WorldStream.cpp and src/rw/DiscObjects.cpp.
constexpr uint32_t magic = 0x57524c44, header = 32, rows = 36, stride = 80;

uint16_t u16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) { return u16(p) | (uint32_t(u16(p + 2)) << 16); }

bool fail(std::string& error, const char* message)
{
    error = message;
    return false;
}
} // namespace

bool World::open(const std::filesystem::path& lvz, std::string& error)
{
    error.clear();
    *this = {};
    auto img = lvz;
    img.replace_extension(".IMG");
    std::ifstream input(lvz, std::ios::binary | std::ios::ate);
    std::ifstream archive(img, std::ios::binary | std::ios::ate);
    if (!input || !archive) return fail(error, "Missing LVZ or companion IMG");
    auto length = input.tellg();
    const std::streamoff limit = archive.tellg();
    if (length <= 0 || length > 8388608 || limit <= 0) return fail(error, "Invalid world file size");
    std::vector<uint8_t> packed(static_cast<size_t>(length)), data(0x63d400);
    if (!input.seekg(0).read(reinterpret_cast<char*>(packed.data()), length))
        return fail(error, "Short LVZ read");
    uLongf bytes = static_cast<uLongf>(data.size());
    uLong used = static_cast<uLong>(packed.size());
    if (uncompress2(data.data(), &bytes, packed.data(), &used) != Z_OK || used != packed.size())
        return fail(error, "Invalid compressed LVZ");
    const auto* p = data.data();
    constexpr uint32_t rootEnd = header + 0x2d4;
    if (bytes < rootEnd || u32(p) != magic || u32(p + 4) || u32(p + 8) != bytes)
        return fail(error, "Unsupported LVZ chunk");
    const auto end = u32(p + 12), count = u32(p + header + 0x12c);
    if (end > bytes || end < rootEnd || !count || count > 65536)
        return fail(error, "Invalid LVZ data section");
    std::vector<Sector> index;
    // The following row provides the end of the current row. The terminal
    // record marks the end of the entire array. Empty rows are permitted.
    for (uint32_t y = 0; y < rows; ++y) {
        const auto* row = p + header + 4 + y * 8;
        const auto first = u32(row), last = u32(row + 8);
        auto x = u32(row + 4);
        if (first < rootEnd || first > last || last > end || (last - first) % header ||
            (last - first) / header > 1024 || x > 0xffff)
            return fail(error, "Invalid LVZ sector row");
        for (auto pos = first; pos < last; pos += header, ++x) {
            const auto* chunk = p + pos;
            const auto size = u32(chunk + 8), body = u32(chunk + 12), offset = u32(chunk + 24);
            if (u32(chunk) != magic || u32(chunk + 4) || size > 0xdc000 ||
                body < header + 0x34 || body > size || u32(chunk + 16) != body ||
                uint64_t(u32(chunk + 20)) * 4 != size - body || uint64_t(offset) + size > uint64_t(limit))
                return fail(error, "Invalid LVZ sector range");
            index.push_back({x, y, offset, size, body});
        }
    }
    if (index.empty()) return fail(error, "Empty LVZ index");
    pages = std::move(index);
    image = std::move(img);
    resources = count;
    return true;
}

bool World::read(size_t index, std::vector<uint8_t>& out, std::string& error) const
{
    error.clear();
    out.clear();
    if (index >= pages.size()) return fail(error, "Invalid sector index");
    const auto& page = pages[index];
    std::ifstream file(image, std::ios::binary);
    std::vector<uint8_t> block(page.size);
    if (!file.seekg(page.offset).read(reinterpret_cast<char*>(block.data()), page.size))
        return fail(error, "Short IMG sector read");
    // All internal offsets include the chunk header, which lives in the LVZ.
    auto inside = [&](uint32_t offset, uint32_t size) {
        return offset >= header && offset <= page.dataSize && size <= page.dataSize - offset;
    };
    const auto* p = block.data();
    auto start = u32(p);
    const auto n = u16(p + 4);
    if (n && !inside(start, n * 8u)) return fail(error, "Invalid sector resource table");
    for (unsigned i = 0; i < n; ++i) {
        const auto* entry = p + (start - header) + 8 * i;
        const auto payload = u32(entry + 4);
        if (u32(entry) >= resources || (payload && !inside(payload, 1)))
            return fail(error, "Invalid sector resource");
    }
    start = u32(p + 8);
    if (!inside(start, 0)) return fail(error, "Invalid first sector pass");
    for (unsigned pass = 0; pass < 8; ++pass) {
        const auto end = u32(p + 12 + pass * 4);
        if (end < start || !inside(end, 0) || (end - start) % stride)
            return fail(error, "Invalid sector instance range");
        for (; start < end; start += stride) {
            const auto* entry = p + (start - header);
            auto matrix = u32(entry + 12);
            if (u16(entry + 2) >= resources || (matrix && !inside(matrix, 64)))
                return fail(error, "Invalid sector instance");
        }
    }
    out.swap(block);
    return true;
}

bool World::instances(size_t index, std::vector<Instance>& out, std::string& error) const
{
    out.clear();
    std::vector<uint8_t> block;
    if (!read(index, block, error)) return false;
    auto p = block.data();
    auto pos = u32(p + 8);
    for (uint8_t pass = 0; pass < 8; ++pass) {
        const auto end = u32(p + 12 + pass * 4);
        for (; pos < end; pos += stride) {
            auto entry = p + (pos - header);
            const auto bits = u16(entry), id = uint16_t(bits & 0x7fff);
            const auto offset = u32(entry + 12);
            auto matrix = offset ? p + (offset - header) : entry + 16;
            Instance instance{id, u16(entry + 2), pass, bool(bits & 0x8000), {}};
            for (unsigned axis = 0; axis < 3; ++axis) {
                auto raw = u32(matrix + 48 + axis * 4);
                std::memcpy(&instance.translation[axis], &raw, sizeof(raw));
                if (!std::isfinite(instance.translation[axis])) {
                    out.clear();
                    return fail(error, "Nonfinite sector matrix");
                }
            }
            out.push_back(instance);
        }
    }
    return true;
}
} // namespace rnc::stories
