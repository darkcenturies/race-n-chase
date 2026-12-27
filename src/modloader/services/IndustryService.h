#pragma once
#include <stdint.h>
/* Copied map-authored values. No engine pointers or entity ownership cross ABI. */
enum Re3IndustryKind { RE3_INDUSTRY_WORKER=0, RE3_INDUSTRY_GUARD=1,
 RE3_INDUSTRY_PARKED=2, RE3_INDUSTRY_TRAFFIC=3, RE3_INDUSTRY_STEAM=4, RE3_INDUSTRY_SMOKE=5,
 RE3_INDUSTRY_BEACON=6, RE3_INDUSTRY_WARNING=7, RE3_INDUSTRY_ARC=8,
 RE3_INDUSTRY_PUMP=9, RE3_INDUSTRY_VENT=10, RE3_INDUSTRY_RELIEF=11, RE3_INDUSTRY_VIBRATING_PIPE=12 };
enum { RE3_INDUSTRY_MAX_RECORDS=192 };
typedef struct Re3IndustryPoint {float x,y,z;} Re3IndustryPoint;
typedef struct Re3IndustryActor {
 char model[24];uint32_t kind,first_hour,last_hour,count;
 float heading; /* actors: radians; beacons/arcs: phase ms; steam: emission radius m */
 Re3IndustryPoint points[64];
} Re3IndustryActor;
typedef struct Re3IndustryService {
 uint32_t size,version;void* user;
 uint32_t (*count)(void*);
 uint32_t (*actor)(void*,uint32_t,Re3IndustryActor*);
 uint32_t (*active)(void*,uint32_t,uint32_t hour);
} Re3IndustryService;
