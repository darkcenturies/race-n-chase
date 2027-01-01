#pragma once
#include "ModText.h"
#include <sstream>

namespace TeamCredits {
// The first line is the heading. The legacy font uses a 32-character
// buffer and treats tildes as commands. Reject an invalid roll as a unit.
inline std::vector<std::string> Parse(const std::string& data)
{
    std::istringstream input(data);
    std::vector<std::string> rows;
    std::string row;
    while (std::getline(input, row)) {
        if (!row.empty() && row.back() == '\r') row.pop_back();
        if (row.size() > 31 || row.find_first_not_of(' ') == row.npos || rows.size() >= 65)
            return {};
        for (unsigned char c : row)
            if (c < 32 || c >= 126) return {};
        rows.push_back(row);
    }
    if (rows.size() < 2) return {};
    return rows;
}

inline const std::vector<std::string>& Rows()
{
    static const auto rows = Parse(ModText::Read("GTA_COLLECTION_CREDITS_TEAM", 4096));
    return rows;
}
}
