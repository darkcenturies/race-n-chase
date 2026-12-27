#include "RncPlugin.h"
#include "StreetPerformance.inc"

RNC_EXPORT const Re3BuskerService* Start(const wchar_t* root, bool continuous)
{
    CampaignBuskerStart(root, true, continuous);
    return CampaignBuskerApi();
}
