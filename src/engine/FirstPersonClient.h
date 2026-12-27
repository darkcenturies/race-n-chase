#pragma once
#include "Re3ModApi.h"
#include "FirstPersonService.h"
#include "CollectionFeatures.h"
#include <cstddef>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t version) noexcept;
namespace re3mod {
inline const Re3FirstPersonService* FirstPerson(){
    if(!CollectionFeatures::FirstPersonPack())return nullptr;
    const auto* host=Re3GetModApi(RE3_MOD_API_VERSION);
    if(!host || host->size<sizeof(Re3ModApi) || !host->service)return nullptr;
    const auto* service=static_cast<const Re3FirstPersonService*>(host->service("gta2k-first-person",1));
    return service && service->size>=offsetof(Re3FirstPersonService,drive_by_arm) && service->version==1?service:nullptr;
}
inline const Re3FirstPersonService* FirstPersonDriveBy(){
    const auto* api=FirstPerson();return api && api->size>=sizeof(Re3FirstPersonService) && api->drive_by_arm && api->drive_by_camera?api:nullptr;
}
inline void FirstPersonReset(){if(const auto* api=FirstPerson())api->reset(api->user);}
inline float FirstPersonStep(float seconds){const auto* api=FirstPerson();return api?api->step(api->user,seconds,1):0.f;}
inline void FirstPersonShot(float radians){if(const auto* api=FirstPerson())api->shot(api->user,radians);}
}
