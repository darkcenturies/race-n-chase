#include "ModData.h"
#include "CollectionFeatures.h"
#include <filesystem>
#include <unordered_set>
#include "Frontend.h"

namespace {
std::unordered_set<CEntity*> portlandEntities;
bool collectPortlandProps;
bool respawningPortlandProps;
bool portlandHasPaths;
struct ManagedPlacements {
    std::string provider;
    std::vector<std::string> scenes;
    bool managed=false;
};

const ManagedPlacements& Placements()
{
    static const auto data=[] {
        ManagedPlacements result;
        for (const auto& row : ModData::Rows("world")) {
            if (row.size()<5 || row[0]!="props") continue;
            for (size_t i=1; i<row.size(); ++i) {
                const auto& part=row[i];
                if (part.empty() || part.front()=='/' || part.back()=='/' ||
                    part.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-./")!=std::string::npos ||
                    part.find("..")!=std::string::npos || (i!=2 && part.find('/')!=std::string::npos) ||
                    (i<=2 && part.find('.')!=std::string::npos) ||
                    (i>=3 && std::filesystem::path(part).extension()!=(i==3?".ide":".ipl"))) return ManagedPlacements{};
            }
            result.provider=row[1];
            for (size_t i=4; i<row.size(); ++i)
                result.scenes.push_back("modloader/"+row[1]+"/"+row[2]+"/maps/"+row[i]);
            result.managed=std::filesystem::is_regular_file("collection-live/"+row[1]+"/placements");
            break;
        }
        return result;
    }();
    return data;
}

bool& PortlandEnabled()
{
    static bool enabled=!Placements().provider.empty() && CollectionFeatures::Component(Placements().provider.c_str(),true);
    return enabled;
}
struct CollectionPropScene {
    bool selected=false;
    bool previous=collectPortlandProps;
    explicit CollectionPropScene(const char* file)
    {
        if (!Placements().managed || !file || !*file) return;
        const auto path=std::filesystem::absolute(file).lexically_normal();
        for (const auto& scene : Placements().scenes)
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

const char* CollectionPlacementProvider() { return Placements().provider.c_str(); }

bool CollectionPortlandProps(bool enabled)
{
    if (portlandHasPaths || !Placements().managed) return false;
    if (PortlandEnabled()==enabled) return true;
    if (enabled) {
        CFileMgr::SetDir("");
        for (const auto& file : Placements().scenes) {
            std::error_code error;
            if (!std::filesystem::is_regular_file(file,error)) return false;
        }
    }
    PortlandEnabled()=enabled;
    if (FrontEndMenuManager.m_bGameNotLoaded) return true;
    if (enabled) {
        respawningPortlandProps=true;
        for (const auto& file : Placements().scenes) CFileLoader::LoadScene(file.c_str());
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
