#pragma once

#include <filesystem>
#include <string>

namespace rnc::unified {

enum class Game { III, VC, SA, LCS, VCS };

struct Detection {
    bool valid;
    std::string reason;
};

// Read-only layout check. Pass a classic PC, OpenLCS or extracted US PS2
// Stories data root. This does not certify every file or check engine support.
Detection checkData(Game game, const std::filesystem::path& root);
bool isOpenLcsData(const std::filesystem::path& root);

} // namespace rnc::unified
