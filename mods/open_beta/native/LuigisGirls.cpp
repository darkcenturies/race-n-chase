#include "RncPlugin.h"
#include "GirlsPolicy.inc"

RNC_EXPORT const Re3GirlsService* Start() {
    CampaignGirlsStart(true);
    return CampaignGirlsApi();
}
