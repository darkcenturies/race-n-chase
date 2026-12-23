#include "Re3ModApi.h"
#include "TextService.h"
#include "TextHost.h"
#include "MenuFlowHost.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
const uint16_t* Re3ModLoaderText(const char* key){
    if(const auto* caption=Re3CampaignMenuCaption(key))return caption;
    const auto* host=Re3GetModApi(1);if(!host || !host->service || !key)return nullptr;
    const auto* service=static_cast<const Re3TextService*>(host->service("modloader-text",1));
    return service && service->size>=sizeof(*service) && service->version==1 && service->lookup?service->lookup(service->user,key):nullptr;
}

const uint16_t* Re3ModTextFallback(const char* key,const uint16_t* original,const uint16_t* missing){
    if(original==missing)if(const auto* fallback=Re3CampaignTextFallback(key))return fallback;
    return original;
}
