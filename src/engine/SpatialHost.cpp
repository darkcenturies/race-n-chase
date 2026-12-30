#include "SpatialHost.h"
#include "CollectionShadows.h"
#include <cmath>
#include "SpatialService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "DistanceControls.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
Re3ViewSettings Re3View;
namespace {
constexpr float minimumDraw = 0.8f;
constexpr float stockDraw = 1.8f;
// Restore the former maximum at the right edge, without extending population range.
constexpr float extendedDraw = stockDraw * (100.f / 70.f);
}
float Re3ViewSettings::clampDraw(float value) const {
    if (!std::isfinite(value)) return stockDraw;
    const float limit = classic ? extendedDraw : stockDraw;
    return value < minimumDraw ? minimumDraw : value > limit ? limit : value;
}
float Re3ViewSettings::drawPosition(float value) const {
    if (!classic) return value - minimumDraw;
    value = clampDraw(value);
    // Keep saved distances in renderer units. Only the slider uses a split scale.
    if (value <= stockDraw) return 0.5f * (value - minimumDraw) / (stockDraw - minimumDraw);
    return 0.5f + 0.5f * (value - stockDraw) / (extendedDraw - stockDraw);
}
float Re3ViewSettings::stepDraw(float value, int direction, int bars) const {
    if (!classic) return clampDraw(value + float(direction) / bars);
    const float position = (std::round(drawPosition(value) * bars) + direction) / bars;
    if (position <= 0.f) return minimumDraw;
    if (position >= 1.f) return extendedDraw;
    if (position == 0.5f) return stockDraw;
    if (position < 0.5f) return minimumDraw + 2.f * position * (stockDraw - minimumDraw);
    return stockDraw + (2.f * position - 1.f) * (extendedDraw - stockDraw);
}
void Re3ViewSettings::normalize(){
    auto range=[](float v){return !std::isfinite(v) || v<1.f ? 1.f : v>3.f ? 3.f : v;};
    vehicleRange=range(vehicleRange);
    pedRange=range(pedRange);
    fullMapLod=fullMapLod>0;
}
// Keep the runtime snapshot separate so a campaign provider cannot overwrite
// the standalone settings when it takes control or unloads.
float Gta2kVehicleSpawnScale=1,Gta2kPedSpawnScale=1,Gta2kShadowScale=1;
float Gta2kBuildingLodScale=1,Gta2kVehicleLodScale=1,Gta2kPedLodScale=1;
const Re3SpatialService* Re3CampaignSpatial(){
    const auto* host=Re3GetModApi(1);if(!host || !host->service)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(spatial) || !campaign->spatial)return nullptr;
    const auto* api=campaign->spatial;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
namespace {float factors[2][8]={{1,1,1,1,1,1,1,1},{1,1,1,1,1,1,1,1}};}
bool Re3NativeBuildingLod = false;
void Re3SpatialSync(){
    if(const auto* api=Re3CampaignSpatial()){
        Re3DistancePreferences values{};values.size=sizeof(values);api->get_preferences(api->user,&values);
        Gta2kBuildingLodScale=values.building_lod;Gta2kVehicleLodScale=values.vehicle_lod;Gta2kPedLodScale=values.ped_lod;
        Gta2kVehicleSpawnScale=values.vehicle_spawn;Gta2kPedSpawnScale=values.ped_spawn;Gta2kShadowScale=values.shadow;
        // Copy policy coefficients once per update/render boundary. Per-object
        // LOD/shadow tests then apply a native scalar transform, avoiding a DLL
        // lookup for every streamed model. Negative inputs retain max() policy.
        for(uint32_t kind=0;kind<8;++kind){factors[0][kind]=api->distance(api->user,kind,1);factors[1][kind]=-api->distance(api->user,kind,-1);}
    }else{
        // Preserve the player's geometry and shadow settings. Distant actors
        // use their cheaper models after the normal detail handoff.
        Gta2kBuildingLodScale=Gta2kVehicleLodScale=Gta2kPedLodScale=Gta2kShadowScale=1;
        Gta2kVehicleSpawnScale=Re3View.vehicleRange;
        Gta2kPedSpawnScale=Re3View.pedRange;
        for(auto& sign:factors){
            for(auto& factor:sign)factor=1;
            sign[RE3_DISTANCE_VEHICLE_VISIBLE]=sign[RE3_DISTANCE_VEHICLE_SPAWN]=Gta2kVehicleSpawnScale;
            sign[RE3_DISTANCE_PED_VISIBLE]=sign[RE3_DISTANCE_PED_SPAWN]=Gta2kPedSpawnScale;
        }
    }
    // Publish alongside the two signed policies. Mod settings can change at runtime.
    Re3NativeBuildingLod = Re3View.classic && factors[0][RE3_DISTANCE_BUILDING_LOD] == 1.f &&
        factors[1][RE3_DISTANCE_BUILDING_LOD] == 1.f;
}
namespace {float Distance(uint32_t kind,float value){return value*factors[value<0?1:0][kind];}}
float Gta2kBuildingLodDistance(float value){return Distance(RE3_DISTANCE_BUILDING_LOD,value);}
float Gta2kVehicleLodDistance(float value){return Distance(RE3_DISTANCE_VEHICLE_LOD,value);}
float Gta2kPedLodDistance(float value){return Distance(RE3_DISTANCE_PED_LOD,value);}
float Gta2kVehicleVisibleDistance(float value){return Distance(RE3_DISTANCE_VEHICLE_VISIBLE,value);}
float Gta2kPedVisibleDistance(float value){return Distance(RE3_DISTANCE_PED_VISIBLE,value);}
float Gta2kVehicleDistance(float value){return Distance(RE3_DISTANCE_VEHICLE_SPAWN,value);}
float Gta2kPedDistance(float value){return Distance(RE3_DISTANCE_PED_SPAWN,value);}
float Gta2kShadowDistance(float value){return CollectionShadows::Rendering()?value*CollectionShadows::distance:Distance(RE3_DISTANCE_SHADOW,value);}
void Gta2kDistancesLoad(){if(const auto* api=Re3CampaignSpatial())api->load(api->user);Re3SpatialSync();}
void Gta2kDistancesSave(){
    if(const auto* api=Re3CampaignSpatial()){
        const Re3DistancePreferences values{sizeof(values),Gta2kBuildingLodScale,Gta2kVehicleLodScale,Gta2kPedLodScale,Gta2kVehicleSpawnScale,Gta2kPedSpawnScale,Gta2kShadowScale};
        api->set_preferences(api->user,&values);Re3SpatialSync();
    }
}
void Gta2kDistancesChanged(float,float){Gta2kDistancesSave();}
void Gta2kDistanceDefaults(bool graphics){if(const auto* api=Re3CampaignSpatial())api->defaults(api->user,graphics?1u:0u);Re3SpatialSync();}
