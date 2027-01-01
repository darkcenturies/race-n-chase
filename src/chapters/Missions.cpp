#include "Missions.h"
#include <fstream>
#include <stdexcept>
#include <utility>

namespace rnc::chapters {
namespace {
constexpr std::size_t maxBytes = 64 * 1024 * 1024;
void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid SCM mission directory");
}
}

Missions Missions::open(const std::filesystem::path& path, ScriptFormat format) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto size = static_cast<std::streamoff>(in.tellg());
    if (size <= 0 || size > static_cast<std::streamoff>(maxBytes)) throw std::runtime_error("Missing or oversized SCM");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!in.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size))
        throw std::runtime_error("Incomplete SCM read");
    return parse(std::move(bytes), format);
}

Missions Missions::parse(std::vector<std::uint8_t> data, ScriptFormat format) {
    Missions result;
    result.prefix = format == ScriptFormat::Stories ? 8u : 0u;
    require(data.size() > result.prefix && data.size() <= maxBytes);
    result.storage = std::move(data);
    auto bytes = Bytes(result.storage).subspan(result.prefix);
    const auto word = [](Bytes bytes, std::size_t at) {
        require(at <= bytes.size() && bytes.size() - at >= 4);
        return std::uint32_t(bytes[at]) | (std::uint32_t(bytes[at+1]) << 8) |
               (std::uint32_t(bytes[at+2]) << 16) | (std::uint32_t(bytes[at+3]) << 24);
    };
    const auto read = [&](std::size_t at) { return word(bytes,at); };
    // These are forward jumps over data sections. All Stories offsets
    // are relative to the script after its pair of leading size words.
    const auto next = [&](std::size_t at) -> std::size_t {
        const auto token = read(at) & 0x00ffffffu;
        require(token == (result.prefix ? 0x060002u : 0x010002u));
        const auto to = read(at + 3);
        require(to >= at + 8 && to <= bytes.size());
        return to;
    };
    const auto table = next(next(0));
    const auto end = next(table);
    const bool extended = format == ScriptFormat::Extended;
    require(bytes[table + 7] == (extended ? 1 : 0));
    const auto mainSize = result.prefix ? word(result.storage, 0) : read(table + 8);
    result.maxSize = read(table + 12);
    if (result.prefix) require(word(result.storage, 4) == result.maxSize);
    const auto count = read(table + 16) & 0xffffu;
    const auto start = table + (extended ? 24 : 20);
    require(count && start + 4 * count == end && end < mainSize && mainSize < bytes.size());
    require(result.maxSize && result.maxSize <= bytes.size());
    result.offsets.reserve(count + 1);
    for (std::size_t i=0; i<count; ++i) {
        auto at = read(start + 4*i);
        require(at < bytes.size() && (i ? at > result.offsets.back() : at == mainSize));
        result.offsets.push_back(at);
    }
    result.offsets.push_back(static_cast<std::uint32_t>(bytes.size()));
    for (std::size_t i=0; i<count; ++i) require(result.mission(i).size() <= result.maxSize);
    return result;
}

Missions::Bytes Missions::mission(std::size_t i) const {
    if (i >= count()) throw std::out_of_range("Bad mission index");
    return Bytes(storage).subspan(prefix + offsets[i], offsets[i+1] - offsets[i]);
}
}
