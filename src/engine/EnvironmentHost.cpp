#include "ModData.h"
#include "common.h"
#include "EnvironmentService.h"
#include "SpatialHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Horizon.h"
#include <cmath>
#include "RoadReflections.h"
#include "CollectionFeatures.h"
#include "CoronaVisibility.h"
#include "AlphaSmoke.h"
#include "Coronas.h"
#include "Camera.h"
#include "Clock.h"
#include "Weather.h"
#include "World.h"
#include "Frontend.h"
#include "Streaming.h"
#include "Game.h"
#include "ParticleMgr.h"
#include "Particle.h"
#include "Timer.h"
#include <cstddef>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3EnvironmentService* Service(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(environment) || !campaign->environment)return nullptr;
    const auto* api=campaign->environment;return api->size>=offsetof(Re3EnvironmentService,published_lod_mode) && api->version==1?api:nullptr;
}
uint32_t Sight(void*,const Re3EnvironmentPoint* a,const Re3EnvironmentPoint* b,uint32_t flags){
    return CWorld::GetIsLineOfSightClear(CVector(a->x,a->y,a->z),CVector(b->x,b->y,b->z),
        (flags&RE3_SIGHT_BUILDINGS)!=0,(flags&RE3_SIGHT_VEHICLES)!=0,(flags&RE3_SIGHT_PEDS)!=0,
        (flags&RE3_SIGHT_OBJECTS)!=0,(flags&RE3_SIGHT_DUMMIES)!=0,(flags&RE3_SIGHT_SEE_THROUGH)!=0,(flags&RE3_SIGHT_CAMERA)!=0)?1u:0u;
}
Re3CoronaFacts Facts(const CRegisteredCorona& corona){
    const auto& eye=TheCamera.GetPosition();const auto& point=corona.coors;
    return {sizeof(Re3CoronaFacts),corona.offScreen?0u:1u,corona.id==CCoronas::SUN_CORONA?1u:0u,CCoronas::SunBlockedByClouds?1u:0u,corona.fadeAlpha,corona.heightAboveRoad,{point.x,point.y,point.z},{eye.x,eye.y,eye.z}};
}
Re3SmokeProfile Profile(const tParticleSystemData& p){return {sizeof(Re3SmokeProfile),p.m_nFadeAlphaInitialIntensity,p.m_nFadeAlphaTime,p.m_nFadeAlphaAmount,p.m_nLifeSpan,p.m_fExpansionRate};}
void Apply(tParticleSystemData& p,const Re3SmokeProfile& value){p.m_nFadeAlphaInitialIntensity=value.alpha;p.m_nFadeAlphaTime=value.fade_time;p.m_nFadeAlphaAmount=value.fade_amount;p.m_fExpansionRate=value.expansion;}
}
bool Re3CampaignEnvironmentAvailable(){return Service()!=nullptr;}
#ifdef RW_D3D11
Re3HorizonLodPolicy Re3HorizonPolicyForPublication()
{
    const auto* api = Service();
    if (!api) return {nullptr, nullptr, 2};
    if (!api->lod_distance) return {};
    if (api->size >= sizeof(*api) && api->published_lod_mode) {
        const int mode = api->published_lod_mode(api->user);
        if (mode >= 0 && mode <= 2) return {nullptr, nullptr, mode};
    }
    return {api->user, api->lod_distance, -1};
}
#endif
namespace {
// A city-wide projection needs only the last building LOD on distant islands.
// Keep the original weather clip for the high-detail streaming pass.
constexpr float cityRange = 12000.f;
float detailRange = 500.f;
}
float Gta2kHorizonClip(float value){
    if(const auto* api=Service())return api->horizon_clip(api->user,value,1);
    detailRange=std::isfinite(value) && value>0 ? value : 500.f;
    if(Re3View.classic && !Re3View.fullMapLod)return detailRange;
    return Max(detailRange,cityRange);
}
float Gta2kHorizonWaterDistance(float value){
    if(const auto* api=Service())return api->horizon_clip(api->user,value,0);
    if(Re3View.classic && !Re3View.fullMapLod)return value;
    return Max(value,cityRange);
}
float Gta2kDetailScanClip(float value,float nearLod){
    if(const auto* api=Service())return api->detail_scan(api->user,value,nearLod);
    return Min(value,Max(detailRange,nearLod));
}
float Gta2kHorizonLodDistance(float value,float limit){
    if(const auto* api=Service())return api->lod_distance(api->user,value,limit);
    if(!Re3View.fullMapLod)return value;
    // GetAtomicFromDistance uses a strict less-than comparison.
    return limit>0 && value>=limit && value<cityRange ? std::nextafter(limit,0.f) : value;
}
int Gta2kHorizonIslandLoading(int value){
    if(const auto* api=Service())return api->island_loading(api->user,value);
#ifdef NO_ISLAND_LOADING
    if(Re3View.classic)return value;
    return CMenuManager::ISLAND_LOADING_HIGH;
#else
    return value;
#endif
}
void Gta2kHorizonChanged(signed char,signed char after){
    const auto* api=Service();if(!api || !api->set_horizon(api->user,after))return;
    if(!FrontEndMenuManager.m_bGameNotLoaded){CStreaming::RemoveUnusedBigBuildings(CGame::currLevel);CStreaming::RequestBigBuildings(CGame::currLevel);}
}
gta2k::RoadReflectionFrame Gta2kRoadReflectionsFrame(){
    Re3RoadFrame frame{};frame.size=sizeof(frame);
    if(const auto* api=Service())api->road_frame(api->user,CClock::GetHours()+CClock::GetMinutes()/60.f,CWeather::WetRoads,&frame);
    else {
        struct Preset { std::string provider; gta2k::RoadReflections settings; };
        static const auto presets = [] {
            std::vector<Preset> result;
            for (const auto& row : ModData::Rows("world")) {
                if (row.size()!=6 || row[0]!="road" || row[1].empty()) continue;
                gta2k::RoadReflections value;
                if (ModData::Number(row[2],value.width) && ModData::Number(row[3],value.length) &&
                    ModData::Number(row[4],value.brightness) && ModData::Number(row[5],value.nightWetness) &&
                    value.nightWetness>=0 && value.nightWetness<=1 && value.width>0 && value.length>0 && value.brightness>=0)
                    result.push_back({row[1],value});
            }
            return result;
        }();
        if (CollectionFeatures::SessionPolicy("EnvironmentPresets"))
            for (const auto& preset : presets)
                if (CollectionFeatures::Component(preset.provider.c_str(),false))
                    return gta2k::RoadReflectionProfile(preset.settings, CClock::GetHours()+CClock::GetMinutes()/60.f, CWeather::WetRoads);
        frame.rain=frame.wetness=CWeather::WetRoads;frame.width=frame.length=frame.brightness=1;}
    return {frame.rain,frame.extra,frame.wetness,frame.width,frame.length,frame.brightness};
}
float Gta2kRoadReflectionBrightness(const gta2k::RoadReflectionFrame& value,const CRegisteredCorona& corona){
    const auto* api=Service();
    if (!api) {
        if (value.extra <= 0.f) return value.rain;
        const auto facts = Facts(corona);
        gta2k::RoadReflectionPoint receiver{};
        bool clear = gta2k::RoadReflectionReceiver(
            {facts.eye.x, facts.eye.y, facts.eye.z}, {facts.light.x, facts.light.y, facts.light.z},
            facts.height, receiver);
        if (clear) {
            const Re3EnvironmentPoint point{receiver.x, receiver.y, receiver.z};
            const auto flags = RE3_SIGHT_BUILDINGS | RE3_SIGHT_OBJECTS | RE3_SIGHT_SEE_THROUGH;
            clear = Sight(nullptr, &facts.eye, &point, flags) != 0;
            // A raised curb can put the receiver just below the pavement.
            // Retry only across a curb-sized rise, keeping the obstruction test.
            if (!clear) {
                bool found = false;
                const float ground = CWorld::FindGroundZFor3DCoord(point.x, point.y, point.z + .25f, &found);
                if (found && ground >= point.z && ground <= point.z + .20f) {
                    const Re3EnvironmentPoint surface{point.x, point.y, ground + .05f};
                    clear = Sight(nullptr, &facts.eye, &surface, flags) != 0;
                }
            }
        }
        return gta2k::RoadReflectionIntensity(value, facts.fade_alpha, clear);
    }
    const Re3RoadFrame frame{sizeof(Re3RoadFrame),value.rain,value.extra,value.wetness,value.width,value.length,value.brightness};
    const auto facts=Facts(corona);return api->road_brightness(api->user,&frame,&facts,Sight,nullptr);
}
bool Gta2kCoronaFlareVisible(const CRegisteredCorona& corona){
    const auto* api=Service();if(!api)return true;const auto facts=Facts(corona);return api->flare_visible(api->user,&facts,Sight,nullptr)!=0;
}
void Gta2kAdaptAlphaSmoke(tParticleSystemData* systems){
    const auto* api=Service();if(!api || !systems)return;
    auto light=Profile(systems[PARTICLE_ENGINE_SMOKE]),heavy=Profile(systems[PARTICLE_ENGINE_SMOKE2]);
    api->adapt_smoke(api->user,&light,&heavy);Apply(systems[PARTICLE_ENGINE_SMOKE],light);Apply(systems[PARTICLE_ENGINE_SMOKE2],heavy);
}
void Gta2kPrepareAlphaEngineSmoke(CParticle* particle){
    const auto* api=Service();if(!api || !particle)return;
    const auto profile=Profile(mod_ParticleSystemManager.m_aParticles[PARTICLE_ENGINE_SMOKE2]);
    Re3SmokeParticle value{sizeof(Re3SmokeParticle),particle->m_fSize,particle->m_fExpansionRate,particle->m_vecVelocity.z,particle->m_nAlpha,particle->m_nRotation};
    if(!api->prepare_smoke(api->user,&profile,CTimer::GetTimeInMilliseconds(),&value))return;
    particle->m_fSize=value.scale;particle->m_fExpansionRate=value.expansion;particle->m_vecVelocity.z=value.velocity_z;particle->m_nAlpha=value.alpha;particle->m_nRotation=value.rotation;
}
