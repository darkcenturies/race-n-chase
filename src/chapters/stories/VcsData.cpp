#include "VcsData.h"

#include <zlib.h>
#include <cmath>
#include <fstream>
#include <locale>
#include <sstream>
#include <vector>

namespace rnc::stories {
namespace {
bool fail(std::string& error, const char* message)
{
    error = message;
    return false;
}

uint32_t little32(const uint8_t* p)
{
    return p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

int16_t signed16(const uint8_t* p)
{
    int value = p[0] | (p[1] << 8);
    return static_cast<int16_t>(value < 32768 ? value : value - 65536);
}

// US PS2 resource image. Layout references: Polarrrris/reVCS v1.0,
// src/leeds/{chunk.h,ResourceImage.cpp} and src/renderer/timecycle.h.
// Only decode the scalar tables. The offsets are relative to the file.
bool disc(const std::vector<uint8_t>& data, TimeTable& table, std::string& error)
{
    std::vector<uint8_t> image(0x68b000);
    uLongf bytes = static_cast<uLongf>(image.size());
    uLong packed = static_cast<uLong>(data.size());
    if (uncompress2(image.data(), &bytes, data.data(), &packed) != Z_OK || packed != data.size())
        return fail(error, "Invalid or oversized compressed GAME.DTZ");
    const auto* p = image.data();
    constexpr uint32_t root = 0x20, field = root + 0x94, required = 0x1e40;
    if (bytes < field + 4 || little32(p) != 0x47544147 || little32(p + 4) != 1 ||
        little32(p + 8) != bytes)
        return fail(error, "Unsupported GAME.DTZ chunk header");
    const auto end = little32(p + 12), offset = little32(p + field);
    if (end > bytes || offset < field + 4 || offset % 4 || offset > end || end - offset < required)
        return fail(error, "Timecycle outside GAME.DTZ data section");
    const auto* tc = p + offset;
    constexpr unsigned stride = 24 * 8;
    for (unsigned h = 0; h < 24; ++h) {
        for (unsigned w = 0; w < 8; ++w) {
            const auto index = h * 8 + w;
            auto& sample = table.timecycle[h][w];
            for (unsigned c = 0; c < 3; ++c) {
                sample.ambient[c] = tc[0x280 + c * stride + index];
                sample.skyTop[c] = tc[0xdc0 + c * stride + index];
                sample.skyBottom[c] = tc[0x1000 + c * stride + index];
            }
            sample.farClip = signed16(tc + 0x1b40 + 2 * index);
            sample.fogStart = signed16(tc + 0x1cc0 + 2 * index);
        }
    }
    return true;
}

using Values = std::array<float, 11>;
using Day = std::array<Values, 24>;

// OpenLCS uses -1 for missing components, including runs across midnight.
bool fillGaps(Day& day)
{
    for (size_t c = 0; c < day.front().size(); ++c) {
        unsigned start = 0;
        while (start < 24 && day[start][c] == -1) ++start;
        if (start == 24) return false;
        for (unsigned a = start; a < start + 24;) {
            unsigned b = a + 1;
            while (day[b % 24][c] == -1) ++b;
            for (unsigned i = a + 1; i < b; ++i) {
                float t = float(i - a) / float(b - a);
                day[i % 24][c] = day[a % 24][c] * (1 - t) + day[b % 24][c] * t;
            }
            a = b;
        }
    }
    return true;
}

bool pc(Layout layout, const std::vector<uint8_t>& data, TimeTable& table, std::string& error)
{
    const unsigned sky = layout == Layout::III ? 6 : layout == Layout::SA ? 9 : 15;
    const unsigned clip = sky + 18;
    std::istringstream input(std::string(data.begin(), data.end()));
    Day day{};
    unsigned row = 0;
    for (std::string line; std::getline(input, line);) {
        auto comment = line.find_first_of("/#");
        if (comment != std::string::npos) line.resize(comment);
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        if (row >= table.slots * table.weathers) return fail(error, "Extra timecycle rows");
        std::istringstream fields(line);
        fields.imbue(std::locale::classic());
        // Read only the common input fields. Later columns vary by edition.
        auto& values = day[row % table.slots];
        for (unsigned i = 0; i <= clip + 1; ++i) {
            float value;
            if (!(fields >> value) || !std::isfinite(value))
                return fail(error, "Invalid timecycle entry");
            if (i < 3) values[i] = value;
            if (i >= sky && i < sky + 6) values[3 + i - sky] = value;
            if (i >= clip) values[9 + i - clip] = value;
        }
        ++row;
        if (row % table.slots) continue;
        if (layout == Layout::OpenLCS && !fillGaps(day)) return fail(error, "Missing OpenLCS day");
        for (unsigned slot = 0; slot < table.slots; ++slot) {
            auto& sample = table.timecycle[slot][row / table.slots - 1];
            const auto& v = day[slot];
            for (unsigned i = 0; i < 9; ++i)
                if (!(v[i] >= 0 && v[i] < 256)) return fail(error, "Invalid timecycle colour");
            for (unsigned c = 0; c < 3; ++c) {
                sample.ambient[c] = static_cast<uint8_t>(v[c]);
                sample.skyTop[c] = static_cast<uint8_t>(v[c + 3]);
                sample.skyBottom[c] = static_cast<uint8_t>(v[c + 6]);
            }
            if (!(v[9] >= -32768 && v[9] < 32768 && v[10] >= -32768 && v[10] < 32768))
                return fail(error, "Invalid timecycle distance");
            sample.farClip = static_cast<int16_t>(v[9]);
            sample.fogStart = static_cast<int16_t>(v[10]);
        }
    }
    return row == table.slots * table.weathers || fail(error, "Incomplete timecycle");
}
} // namespace

bool loadTimecycle(Layout layout, const std::filesystem::path& root, TimeTable& out, std::string& error)
{
    error.clear();
    TimeTable table{};
    table.slots = 24;
    for (uint8_t h = 0; h < 24; ++h) table.hours[h] = h;
    switch (layout) {
    case Layout::III: table.weathers = 4; break;
    case Layout::VC: table.weathers = 7; break;
    case Layout::OpenLCS: case Layout::VCS: table.weathers = 8; break;
    case Layout::SA:
        table.slots = 8;
        table.hours = {0, 5, 6, 7, 12, 19, 20, 22};
        table.weathers = 23;
        break;
    default: return fail(error, "Unknown timecycle layout");
    }
    const bool vcs = layout == Layout::VCS;
    std::ifstream file(root / (vcs ? "PS2/GAME.DTZ" : "data/timecyc.dat"), std::ios::binary | std::ios::ate);
    if (!file && !vcs) file.open(root / "data/TIMECYC.DAT", std::ios::binary | std::ios::ate);
    if (!file) return fail(error, vcs ? "Cannot open PS2/GAME.DTZ" : "Cannot open data/timecyc.dat");
    const auto size = file.tellg();
    if (size <= 0 || size > (vcs ? 8388608 : 1048576)) return fail(error, "Invalid timecycle input size");
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (!file.seekg(0).read(reinterpret_cast<char*>(data.data()), size)) return fail(error, "Short timecycle read");
    if (!(vcs ? disc(data, table, error) : pc(layout, data, table, error))) return false;
    out = table;
    return true;
}
} // namespace rnc::stories
