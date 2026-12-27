#include "RncPlugin.h"
#include "ShadowPolicy.inc"

RNC_EXPORT const Re3ShadowService* Start() {
    return CampaignShadowApi();
}
