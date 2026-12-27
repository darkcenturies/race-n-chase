#ifndef RE3_TIMING_SERVICE_H
#define RE3_TIMING_SERVICE_H
#include <stdint.h>
typedef struct Re3TimingPreferences {uint32_t size,enabled,groups;} Re3TimingPreferences;
typedef struct Re3TimingService {
    uint32_t size,version;
    void* user;
    void (*update)(void*,float step,double real_milliseconds,uint32_t paused);
    uint32_t (*active)(void*,int32_t group);
    uint32_t (*tick)(void*,int32_t group);
    uint32_t (*counter)(void*,int32_t group,uint32_t native_counter);
    float (*frames)(void*,int32_t group,float live_step);
    float (*decay)(void*,int32_t group,float per_frame,float live_step);
    float (*blend)(void*,int32_t group,float per_frame,float live_step);
    float (*real_frames)(void*,int32_t group);
    float (*support_step)(void*,int32_t group,float live_step);
    int32_t (*vibration)(void*,int32_t pad,int32_t remaining,float live_step);
    void (*preferences)(void*,Re3TimingPreferences*);
    void (*set_preferences)(void*,const Re3TimingPreferences*);
} Re3TimingService;
#endif
