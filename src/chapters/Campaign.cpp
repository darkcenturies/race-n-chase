#include "Campaign.h"
#include <stdexcept>
#include <utility>

namespace rnc::chapters {
using stories::Layout;
namespace {
Layout layout(const std::wstring& format) {
    if (format == L"iii-pc") return Layout::III;
    if (format == L"vc-pc") return Layout::VC;
    if (format == L"sa-pc") return Layout::SA;
    if (format == L"lcs-pc") return Layout::OpenLCS;
    if (format == L"vcs-disc") return Layout::VCS;
    throw std::runtime_error("Unrecognized asset layout");
}
}

bool Campaign::playable() const {
    // The current VM implements only the classic III commands. Do not feed
    // other scripts to it merely because their directory was readable.
    return layout(source.chapter.format) == Layout::III &&
           scripts.main().size() <= 128u*1024 && scripts.largest() <= 32u*1024 &&
           scripts.count() <= 120;
}

Campaign Campaign::load(Mount mount) {
    const auto assets = layout(mount.chapter.format);
    const bool packed = assets == Layout::VCS;
    const auto format = packed || assets == Layout::OpenLCS ? ScriptFormat::Stories :
                        assets == Layout::SA ? ScriptFormat::Extended : ScriptFormat::Classic;
    auto missions = Missions::open(mount.script, format);
    Campaign campaign{std::move(mount), std::move(missions), {}, {}, {}};
    std::string error;
    (void)campaign.source.asset(packed ? "PS2/GAME.DTZ" : "data/timecyc.dat");
    if (!stories::loadTimecycle(assets, campaign.source.data, campaign.sky, error))
        throw std::runtime_error(error);
    const auto image = campaign.source.asset(packed ? "PS2/MOCAPPS2.IMG" : "models/gta3.img");
    if (assets != Layout::SA)
        (void)campaign.source.asset(packed ? "PS2/MOCAPPS2.DIR" : "models/gta3.dir");
    if (!campaign.archive.open(image, error)) throw std::runtime_error(error);
    const auto& volumes = campaign.source.chapter.volumes;
    if (packed != campaign.source.chapter.manifest.empty())
        throw std::runtime_error("Mismatched placement manifest");
    if (packed && !campaign.source.chapter.grid.width) throw std::runtime_error("Missing sector grid");
    if (packed != !volumes.empty()) throw std::runtime_error("Mismatched world data layout");
    campaign.volumes.reserve(volumes.size());
    for (const auto& name : volumes) {
        auto imageName = name;
        (void)campaign.source.asset(imageName.replace_extension(".IMG"));
        if (!campaign.volumes.emplace_back().open(campaign.source.asset(name), error))
            throw std::runtime_error(error);
    }
    return campaign;
}
}
