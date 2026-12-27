#include "Re3ModApi.h"
#include "CampaignService.h"
#include "Upstate.h"
#include "CollectionFeatures.h"
#include "MasksModelTraits.h"
#include <stdexcept>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3CampaignService* World(){
    const auto* api=Re3GetModApi(RE3_MOD_API_VERSION);
    if(!api || api->size<sizeof(Re3ModApi) || !api->service)return nullptr;
    const auto* world=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));
    return world && world->size>=RE3_CAMPAIGN_BYTES_THROUGH(text) && world->version==1?world:nullptr;
}
}
void Gta2kValidateGame(){if(!World())throw std::runtime_error("The required GTA 2000 campaign mod did not load.");}
bool Gta2kWorldEnabled(){return World()!=nullptr || CollectionFeatures::LegacyMasks();}
bool Gta2kGta3dEnabled(){return Gta2kWorldEnabled();}
bool Gta2kGta3dCampaignEnabled(){return Gta2kWorldEnabled();}
const char* Gta2kWorldName(){const auto* world=World();return world?world->save_namespace(world->user):"stock";}
const char* Gta2kWorldDat(){const auto* world=World();return world?world->world_dat(world->user):"DATA/GTA3.DAT";}
const char* Gta2kWorldCullCache(){const auto* world=World();return world?world->cull_cache(world->user):"data/cullzone.dat";}
const char* Gta2kWorldMap(){const auto* world=World();return world?world->map(world->user):"";}
int Gta2kUpstateLimit(int stock,int expanded){return Gta2kWorldEnabled()?expanded:stock;}
const std::uint32_t& Gta2kUpstateSaveBytes(){static std::uint32_t bytes;const auto* world=World();bytes=world?world->save_bytes:(CollectionFeatures::LegacyMasks()?806916u:201729u);return bytes;}
std::string Gta2kUpstateFile(const char* file){const auto* world=World();return world?std::string(world->resolve(world->user,file)):std::string(file);}
const char* Gta2kUpstateSaveDirectory(){const auto* world=World();return world?world->save_directory(world->user):"userfiles";}
void Gta2kUpstateResetTraits(){if(const auto* world=World())world->reset_traits(world->user);else if(CollectionFeatures::LegacyMasks())MasksModelTraits::Reset();}
void Gta2kUpstateMatchModel(const char* name,int id){if(const auto* world=World())world->match_model(world->user,name,id);else if(CollectionFeatures::LegacyMasks())MasksModelTraits::Match(name,id);}
bool Gta2kUpstateModelTrait(int category,int id){const auto* world=World();if(world)return world->model_trait(world->user,category,id)!=0;
    return CollectionFeatures::LegacyMasks() && category>=0 && category<4 && MasksModelTraits::Has(static_cast<MasksModelTraits::Trait>(category),id);}
unsigned short* Gta2kUpstateText(const char* key){const auto* world=World();return world?const_cast<unsigned short*>(world->text(world->user,key)):nullptr;}
