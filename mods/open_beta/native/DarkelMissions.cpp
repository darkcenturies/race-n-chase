#include "RncPlugin.h"
#include "DarkelPolicy.inc"
#include "MissionEvents.h"

MissionEvents events{};
RNC_EXPORT const Re3DarkelService* Start(const wchar_t* root,const MissionEvents& callbacks) {
    events=callbacks;
    CampaignDarkelStart(root);
    return CampaignDarkelApi();
}
