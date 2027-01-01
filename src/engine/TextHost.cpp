#include "Re3ModApi.h"
#include "TextService.h"
#include "TextHost.h"
#include "ExtendedText.h"
#include "CollectionFeatures.h"
#include <cstring>
#include "MenuFlowHost.h"
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
const uint16_t* Re3ModLoaderText(const char* key){
    if(const auto* caption=Re3CampaignMenuCaption(key))return caption;
    const auto* host=Re3GetModApi(1);if(!host || !host->service || !key)return nullptr;
    const auto* service=static_cast<const Re3TextService*>(host->service("modloader-text",1));
    return service && service->size>=sizeof(*service) && service->version==1 && service->lookup?service->lookup(service->user,key):nullptr;
}

static bool IsControlActionCaption(const char* key){
    // Match the mixed-case actions in the GXT on both the binding lists and
    // controller diagram. The FEC_ family also contains headings and key names.
    return !std::strcmp(key,"FEC_WAL") || !std::strcmp(key,"FEC_RZO") ||
           !std::strcmp(key,"FEC_REL") || !std::strcmp(key,"FEC_ATK") ||
           !std::strcmp(key,"FEC_NRS") || !std::strcmp(key,"FEC_PRS") ||
           !std::strcmp(key,"FEC_RTC");
}

const uint16_t* Re3ModTextFallback(const char* key,const uint16_t* original,const uint16_t* missing){
    if(original==missing)if(const auto* fallback=Re3CampaignTextFallback(key))return fallback;
    // Classic reads the retail GXT, which predates the extra graphics and
    // controller settings. Only fill missing labels in the linked player.
    const bool betaControl = original==missing && key &&
        (CollectionFeatures::SessionPolicy("ControlCaptions")) &&
        (!std::strncmp(key,"FEC_",4) || !std::strncmp(key,"FM_FP",5) ||
         !std::strcmp(key,"FED_BRL") || !std::strcmp(key,"FET_AGS") ||
         !std::strcmp(key,"FED_MBL") || !std::strcmp(key,"FEM_AUT") ||
         !std::strcmp(key,"FEM_SCF") || !std::strcmp(key,"FED_FLS") ||
         !std::strcmp(key,"FED_WND") || !std::strcmp(key,"FED_AAS") ||
         !std::strcmp(key,"FEM_ISL") || !std::strcmp(key,"FEM_LOW") ||
         !std::strcmp(key,"FEM_MED") || !std::strcmp(key,"FEM_HIG") ||
         !std::strcmp(key,"FEM_2PR") || !std::strcmp(key,"FED_CLF"));
    // Retain translations and campaign overrides. Retail GXT lacks Extended's GPS and photo labels.
    if(original==missing && key && (betaControl || !std::strncmp(key,"PM_",3) || !std::strcmp(key,"FEM_PHT") || !std::strcmp(key,"FET_AGC") || !std::strcmp(key,"FED_GPS") ||
        !std::strcmp(key,"FEM_PED") || !std::strcmp(key,"FEM_CAR") ||
        !std::strcmp(key,"FM_VSPD") || !std::strcmp(key,"FM_PSPD") ||
        !std::strcmp(key,"FM_SKYL") || !std::strcmp(key,"FEM_CSB") ||
        !std::strcmp(key,"FM_CBLR") || !std::strcmp(key,"FM_CSTP") ||
        !std::strcmp(key,"FEM_NON") || !std::strcmp(key,"FEM_SIM") ||
        !std::strcmp(key,"FEM_NRM") || !std::strcmp(key,"FEM_MOB"))) {
        if(auto* label=ExtendedFallbackText(key)) {
            if(betaControl && IsControlActionCaption(key))return label;
            // The English fallback uses the upright slots of the GTA III heading font.
            for(auto* c=label; *c; ++c) if(*c>='a' && *c<='z') *c -= 'a'-'A';
            return label;
        }
    }
    return original;
}
