#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace rnc::stream {

struct Entry {
    std::string name;     // ASCII lowercase, never a filesystem path.
    std::uint64_t offset; // Byte range in the image.
    std::uint64_t size;
};

// A read-only session over an IMG and either its sidecar DIR or embedded
// VER2 directory. One reader per thread. Reopening invalidates entry pointers.
class Archive {
public:
    bool open(const std::filesystem::path& image, std::string& error);
    // Sector numbering, empty slots and original case matter to the
    // classic streaming directory. This view preserves all three.
    const std::vector<std::uint8_t>& classicIndex() const noexcept { return classic_; }
    std::size_t recordCount() const noexcept { return records_; } // Includes empty placeholders.
    const std::vector<Entry>& entries() const noexcept { return entries_; }
    const Entry* find(std::string_view name) const;
    bool read(std::string_view name, std::vector<std::uint8_t>& bytes, std::string& error) const;
    bool readRange(std::string_view name, std::uint64_t start, std::size_t count,
                   std::vector<std::uint8_t>& bytes, std::string& error) const;

private:
    mutable std::ifstream image_;
    std::size_t records_{};
    std::vector<Entry> entries_;
    std::vector<std::uint8_t> classic_;
    std::vector<std::size_t> byName_;
};

} // namespace rnc::stream
