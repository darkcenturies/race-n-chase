#pragma once
#include "RoadReflectionsLogic.h"
struct CRegisteredCorona;
extern gta2k::RoadReflections Gta2kRoadReflections;
void Gta2kRoadReflectionsLoad();
gta2k::RoadReflectionFrame Gta2kRoadReflectionsFrame();
float Gta2kRoadReflectionBrightness(const gta2k::RoadReflectionFrame&,const CRegisteredCorona&);
#ifdef GTA2K_SOURCE_TESTING
extern unsigned Gta2kRoadReflectionDraws,Gta2kRoadReflectionBlocked;
extern unsigned Gta2kRoadProbeLampId,Gta2kRoadProbeLampDraws;
#endif
