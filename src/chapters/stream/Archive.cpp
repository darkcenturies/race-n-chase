#include "Archive.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace rnc::stream {
namespace {
namespace fs = std::filesystem;
constexpr std::uint64_t sector = 2048;
constexpr std::uint64_t rowBytes = 32;
constexpr std::uint64_t maxRecords = 262144;
constexpr std::uint64_t maxRead = 128ull << 20;

bool fail(std::string& error, const char* message)
{
    error = message;
    return false;
}

std::uint32_t little(const std::uint8_t* b)
{
    return b[0] | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) | (std::uint32_t(b[3]) << 24);
}

std::string normalize(std::string_view name)
{
    if (name.empty() || name.size() > 24 || name == "." || name == "..") return {};
    std::string key(name);
    for (char& c : key) {
        if (c < 32 || c > 126 || c == '/' || c == '\\' || c == ':') return {};
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return key;
}

bool readAt(std::ifstream& file, std::uint64_t pos, void* dst, std::size_t n)
{
    file.clear();
    return file.seekg(static_cast<std::streamoff>(pos)) &&
           file.read(static_cast<char*>(dst), static_cast<std::streamsize>(n));
}

bool unpaddedTexture(std::ifstream& file, const Entry& entry, std::uint64_t available)
{
    // Converted archives may omit the last sector's padding. Accept only a
    // complete RenderWare texture dictionary ending exactly at the physical EOF.
    if (entry.size - available >= sector || available < 12 ||
        entry.name.size() < 4 || entry.name.compare(entry.name.size() - 4, 4, ".txd") != 0)
        return false;
    std::uint8_t header[12];
    return readAt(file, entry.offset, header, sizeof header) &&
           little(header) == 0x16 && little(header + 4) == available - sizeof header;
}
} // namespace

bool Archive::open(const fs::path& image, std::string& error)
{
    *this = Archive{};
    error.clear();
    std::error_code ec;
    if (!fs::is_regular_file(image, ec)) return fail(error, "Archive image not found.");
    std::ifstream source(image, std::ios::binary | std::ios::ate);
    const auto length = source.tellg();
    if (length < std::streamoff(8)) return fail(error, "Unreadable or truncated archive.");
    const auto bytes = static_cast<std::uint64_t>(length);
    std::uint8_t header[8];
    if (!readAt(source, 0, header, sizeof header)) return fail(error, "Cannot read archive header.");
    const bool embedded = little(header) == 0x32524556; // VER2
    std::ifstream sidecar;
    std::uint64_t count = 0, start = 0;
    if (embedded) {
        count = little(header + 4);
        if (count > (bytes - sizeof header) / rowBytes) return fail(error, "Truncated VER2 directory.");
        start = ((sizeof header + count * rowBytes + sector - 1) / sector) * sector;
    } else {
        auto path = image;
        path.replace_extension(".dir");
        if (!fs::is_regular_file(path, ec)) path.replace_extension(".DIR");
        if (!fs::is_regular_file(path, ec)) return fail(error, "Missing companion DIR file.");
        sidecar.open(path, std::ios::binary | std::ios::ate);
        const auto size = sidecar.tellg();
        if (size <= std::streamoff(0) || static_cast<std::uint64_t>(size) % rowBytes)
            return fail(error, "Malformed companion directory.");
        count = static_cast<std::uint64_t>(size) / rowBytes;
        sidecar.seekg(0);
    }
    if (!count || count > maxRecords || start >= bytes) return fail(error, "Invalid archive directory size.");

    std::vector<std::uint8_t> classic;
    if (!embedded) classic.reserve(static_cast<std::size_t>(count)*rowBytes);
    auto& directory = embedded ? source : sidecar;
    std::vector<Entry> entries;
    entries.reserve(static_cast<std::size_t>(count));
    for (std::uint64_t i = 0; i < count; ++i) {
        std::uint8_t row[rowBytes];
        if (!directory.read(reinterpret_cast<char*>(row), sizeof row))
            return fail(error, "Cannot read archive directory.");
        if (!embedded) classic.insert(classic.end(), row, row+rowBytes);
        const auto packed = little(row + 4);
        // VER2 has two 16-bit lengths. Use the actual sector count when set.
        const auto sectors = !embedded ? packed : (packed >> 16) ? packed >> 16 : packed & 0xffffu;
        if (!sectors) continue;
        const char* name = reinterpret_cast<const char*>(row + 8);
        const auto end = std::find(name, name + 24, '\0');
        Entry entry{normalize({name, static_cast<std::size_t>(end - name)}),
                    little(row) * sector, sectors * sector};
        if (entry.name.empty()) return fail(error, "Invalid archive entry name.");
        if (entry.offset < start || entry.offset >= bytes) return fail(error, "Invalid archive sector offset.");
        const auto available = bytes - entry.offset;
        if (entry.size > available) {
            if (embedded || !unpaddedTexture(source, entry, available))
                return fail(error, "Archive entry extends beyond the image.");
            entry.size = available;
        }
        entries.push_back(std::move(entry));
    }
    if (entries.empty()) return fail(error, "Archive contains no readable entries.");

    std::vector<std::size_t> order(entries.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(), [&](auto a, auto b) { return entries[a].offset < entries[b].offset; });
    for (std::size_t i = 1; i < order.size(); ++i) {
        const auto& prev = entries[order[i - 1]];
        if (prev.offset + prev.size > entries[order[i]].offset) return fail(error, "Overlapping archive entries.");
    }
    std::sort(order.begin(), order.end(), [&](auto a, auto b) { return entries[a].name < entries[b].name; });
    for (std::size_t i = 1; i < order.size(); ++i)
        if (entries[order[i - 1]].name == entries[order[i]].name) return fail(error, "Duplicate archive entry.");

    classic_ = std::move(classic);
    image_ = std::move(source);
    records_ = static_cast<std::size_t>(count);
    entries_ = std::move(entries);
    byName_ = std::move(order);
    return true;
}

const Entry* Archive::find(std::string_view name) const
{
    const auto key = normalize(name);
    const auto it = std::lower_bound(byName_.begin(), byName_.end(), key,
        [&](std::size_t index, const auto& value) { return entries_[index].name < value; });
    return it != byName_.end() && entries_[*it].name == key ? &entries_[*it] : nullptr;
}

bool Archive::read(std::string_view name, std::vector<std::uint8_t>& bytes, std::string& error) const
{
    const auto* entry = find(name);
    if (!entry || entry->size > maxRead) {
        bytes.clear();
        return fail(error, entry ? "Archive entry too large. Use readRange." : "Archive entry not found.");
    }
    return readRange(name, 0, static_cast<std::size_t>(entry->size), bytes, error);
}

bool Archive::readRange(std::string_view name, std::uint64_t start, std::size_t count,
                        std::vector<std::uint8_t>& bytes, std::string& error) const
{
    const auto* entry = find(name);
    bytes.clear();
    error.clear();
    if (!entry) return fail(error, "Archive entry not found.");
    if (count > maxRead || start > entry->size || count > entry->size - start)
        return fail(error, "Archive read exceeds entry or transfer limit.");
    if (!count) return true;
    bytes.resize(count);
    if (readAt(image_, entry->offset + start, bytes.data(), count)) return true;
    bytes.clear();
    return fail(error, "Short read from archive.");
}

} // namespace rnc::stream
