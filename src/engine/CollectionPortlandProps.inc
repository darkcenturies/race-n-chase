#include "CollectionFeatures.h"
#include <filesystem>
#include <unordered_set>
#include "Frontend.h"

namespace {
std::unordered_set<CEntity*> portlandEntities;
bool collectPortlandProps;
bool respawningPortlandProps;
bool portlandHasPaths;
bool& PortlandEnabled()
{
    static bool enabled=CollectionFeatures::Component("restoredguy-restored-mapping",true);
    return enabled;
}
const char* const propScenes[] = {
    "modloader/restoredguy-restored-mapping/world/portland2019/data/maps/07_props.ipl",
    "modloader/restoredguy-restored-mapping/world/portland2019/data/maps/08_trees.ipl"
};
struct CollectionPropScene {
    bool selected=false;
    bool previous=collectPortlandProps;
    explicit CollectionPropScene(const char* file)
    {
        static const bool managed=std::filesystem::is_regular_file("collection-live/restoredguy-restored-mapping/placements");
        if (!managed || !file || !*file) return;
        const auto path=std::filesystem::absolute(file).lexically_normal();
        for (auto scene : propScenes)
            if (!_wcsicmp(path.c_str(),std::filesystem::absolute(scene).lexically_normal().c_str())) selected=true;
        collectPortlandProps=selected;
    }
    bool skipInstance(const char* line) const {
        if (!selected || PortlandEnabled()) return false;
        int model=-1;
        if (sscanf(line,"%d",&model)==1 && model>=0 && ThePaths.IsPathObject(model)) portlandHasPaths=true;
        return true;
    }
    ~CollectionPropScene() { collectPortlandProps=previous; }
};
}

void CollectionForgetPortlandEntity(CEntity* entity)
{
    BetaMap::forget(entity);
    if (!portlandEntities.empty()) portlandEntities.erase(entity);
}

void CollectionTransferPortlandEntity(CEntity* oldEntity,CEntity* newEntity)
{
    BetaMap::transfer(oldEntity, newEntity);
    if (portlandEntities.erase(oldEntity)) portlandEntities.insert(newEntity);
}

bool CollectionPortlandProps(bool enabled)
{
    if (portlandHasPaths) return false;
    if (PortlandEnabled()==enabled) return true;
    PortlandEnabled()=enabled;
    if (FrontEndMenuManager.m_bGameNotLoaded) return true;
    if (enabled) {
        CFileMgr::SetDir("");
        respawningPortlandProps=true;
        for (auto file : propScenes) CFileLoader::LoadScene(file);
        respawningPortlandProps=false;
    } else {
        while (!portlandEntities.empty()) {
            auto* entity=*portlandEntities.begin();
            portlandEntities.erase(entity);
            CWorld::Remove(entity);
            delete entity;
        }
    }
    return true;
}
