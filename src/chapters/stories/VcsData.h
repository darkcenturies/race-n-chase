#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace rnc::stories {
enum class Layout { III, VC, SA, OpenLCS, VCS };

struct TimeSample {
    std::array<uint8_t, 3> ambient{}, skyTop{}, skyBottom{};
    int16_t farClip{}, fogStart{};
};

struct TimeTable {
    unsigned slots{}, weathers{};
    std::array<uint8_t, 24> hours{}; // actual clock hour for each slot
    std::array<std::array<TimeSample, 23>, 24> timecycle{}; // [slot][weather]
};

// Reads only the data in the selected directory. For the PC layouts this
// is the folder containing data/timecyc.dat. VCS uses PS2/GAME.DTZ.
bool loadTimecycle(Layout layout, const std::filesystem::path& root, TimeTable& out, std::string& error);
} // namespace rnc::stories
