#include "MissionEvents.h"
extern MissionEvents events;
bool BetaVanBegin() { return events.vanBegin(); }
int BetaVanTick(uint32_t now) { return events.vanTick(now); }
void BetaVanEnd() { events.vanEnd(); }
bool BetaDarkelStory() { return events.story(); }
void BetaEndShot() { events.endShot(); }
bool BetaShotActive() { return events.inShot(); }
bool BetaHoldShot(uint32_t now) { return events.holdShot(now); }
void BetaStartShot(int job,Re3DarkelPoint subject,uint32_t now) { events.startShot(job,subject,now); }
#include "MissionPolicy.inc"
