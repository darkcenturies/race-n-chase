#include "VcsData.h"
#include <iostream>

int main(int argc, char** argv)
{
    using namespace rnc::stories;
    if (argc != 3) return 2;
    const std::string name = argv[1];
    Layout layout;
    if (name == "iii") layout = Layout::III;
    else if (name == "vc") layout = Layout::VC;
    else if (name == "sa") layout = Layout::SA;
    else if (name == "openlcs") layout = Layout::OpenLCS;
    else if (name == "vcs") layout = Layout::VCS;
    else return 2;
    TimeTable table{};
    std::string error;
    if (!loadTimecycle(layout, argv[2], table, error)) {
        std::cerr << error << '\n';
        return 1;
    }
    for (unsigned s = 0; s < table.slots; ++s) {
        for (unsigned w = 0; w < table.weathers; ++w) {
            const auto& t = table.timecycle[s][w];
            std::cout << +table.hours[s] << ' ' << w;
            for (const auto& rgb : {t.ambient, t.skyTop, t.skyBottom})
                for (auto v : rgb) std::cout << ' ' << +v;
            std::cout << ' ' << t.farClip << ' ' << t.fogStart << '\n';
        }
    }
}
