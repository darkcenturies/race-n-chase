#include "RncPlugin.h"
#include "ObjectiveBlipFlash.h"

RNC_EXPORT bool DrawObjective(unsigned now) { return gta2k::ObjectiveBlipOn(now); }
