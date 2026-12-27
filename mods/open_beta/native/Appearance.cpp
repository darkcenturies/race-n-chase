#include "RncPlugin.h"
#include "AppearancePolicy.inc"

RNC_EXPORT const Re3AppearanceService* Start(const wchar_t* path) {
    CampaignAppearanceStart(path);
    return CampaignAppearanceApi();
}
