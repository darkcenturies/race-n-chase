#pragma once
#include "HudService.h"
#include "beta-navigation/ObjectiveColour.h"

// Use the same defaults and red-cue test as GTA 2000, without switching HUDs.
inline uint32_t BetaNavigationColour(uint32_t role, uint32_t original)
{
    using namespace gta2k;
    switch (role) {
    case RE3_HUD_OBJECTIVE:
        return ObjectiveColour(RedObjectiveColour(original) ? DefaultCueColour : DefaultObjectiveColour, original);
    case RE3_HUD_CUE:          return ObjectiveColour(DefaultCueColour, original);
    case RE3_HUD_MISSION_GPS:  return ObjectiveColour(DefaultMissionGpsColour, original);
    case RE3_HUD_WAYPOINT:     return ObjectiveColour(DefaultWaypointColour, original);
    case RE3_HUD_WAYPOINT_GPS: return ObjectiveColour(DefaultWaypointGpsColour, original);
    case RE3_HUD_ARROW:        return ObjectiveColour(DefaultArrowColour, original);
    case RE3_HUD_WORLD_ARROW:  return ObjectiveColour(DefaultWorldArrowColour, original);
    default:                   return original;
    }
}
