#pragma once
#include "content/Catalog.h"
#include "Missions.h"
#include "VcsData.h"
#include "Archive.h"
#include "stories/World.h"

namespace rnc::chapters {
struct Campaign {
    Mount source;
    Missions scripts;
    stories::TimeTable sky;
    stream::Archive archive;
    std::vector<stories::World> volumes;
    bool playable() const;
    static Campaign load(Mount mount);
};
}
