#ifndef RE3_EFFECTS_SERVICE_H
#define RE3_EFFECTS_SERVICE_H
#include <stdint.h>
/* Engine-thread value interface. All colours, weather and light descriptions
 * are copied. No renderer resources or native entity pointers cross this ABI. */
enum Re3EffectLightKind { RE3_LIGHT_NONE, RE3_LIGHT_TRAFFIC, RE3_LIGHT_WORLD,
    RE3_LIGHT_VEHICLE, RE3_LIGHT_REAR, RE3_LIGHT_STREET };
enum Re3EffectDistance { RE3_EFFECT_FAR_CLIP, RE3_EFFECT_FOG_START, RE3_EFFECT_FOG_END };
enum Re3EffectSetting { RE3_EFFECT_ANISOTROPY, RE3_EFFECT_GAMEPLAY_BLUR, RE3_EFFECT_DEFAULT_FILTER, RE3_EFFECT_DEFAULT_MOTION, RE3_EFFECT_TIMED_BLUR, RE3_EFFECT_RESET_DISTANCES };
typedef struct Re3EffectsWeather {
    float skyTop[3],skyBottom[3],ambient[3],filter[4];
    float cloudTop[3],cloudBottom[3],lowCloud[3],sunCorona[3];
} Re3EffectsWeather;
typedef struct Re3EffectsWeatherFacts {
    uint32_t size,default_timecycle;
    float hour,weather_weight;
} Re3EffectsWeatherFacts;
typedef struct Re3EffectsLights {
    uint32_t size;float ambient[3],dynamic[3],directional[3];
    /* Optional v1 tail. Host supplies weather/sun, module returns direction. */
    uint32_t lightning,override_direction;
    float sun[3],cloud,fog,rain,direction[3];
} Re3EffectsLights;
typedef struct Re3EffectsLight {
    uint32_t size,kind;float radius,red,green,blue,front_x,front_y,side_x,side_y;
} Re3EffectsLight;
typedef struct Re3EffectsHalo {
    uint32_t size,kind;float hour,radius,fog,red,green,blue;
    float halo_radius,halo_red,halo_green,halo_blue,core_radius,core_colour;
} Re3EffectsHalo;
typedef struct Re3EffectsMaterial {
    uint32_t size,vehicle,wreck;float coefficient,shininess,specularity,fallback;
} Re3EffectsMaterial;
typedef struct Re3EffectsInput {
    uint32_t size,key,modifiers,down,focused,menu;
} Re3EffectsInput;
typedef struct Re3EffectsBlurFrame { uint32_t size,reset;double seconds; } Re3EffectsBlurFrame;
typedef struct Re3EffectsBlurWeights { double current,history; } Re3EffectsBlurWeights;
typedef struct Re3EffectsService {
    uint32_t size,version;void* user;
    uint32_t (*active)(void*);
    void (*weather)(void*,const Re3EffectsWeatherFacts*,Re3EffectsWeather*);
    float (*dynamic_ambient)(void*,float,int32_t,uint32_t lightning);
    void (*lights)(void*,float hour,Re3EffectsLights*);
    void (*filter)(void*,float hour,float* four_channels);
    float (*distance)(void*,uint32_t,float original,float start,float far_clip);
    int32_t (*anisotropy)(void*,int32_t maximum);
    float (*sprite)(void*,float original,float hour,uint32_t traffic);
    void (*corona)(void*,Re3EffectsLight*);
    void (*point)(void*,Re3EffectsLight*);
    void (*surface)(void*,Re3EffectsLight*);
    void (*halo)(void*,Re3EffectsHalo*);
    void (*material)(void*,Re3EffectsMaterial*);
    float (*rear_size)(void*);
    float (*headlight_size)(void*,float original,uint32_t streak);
    int32_t (*setting)(void*,uint32_t);
    uint32_t (*set_setting)(void*,uint32_t,int32_t);
    uint32_t (*reload_key)(void*);
    uint32_t (*process)(void*,const Re3EffectsInput*);
    uint32_t (*generation)(void*);
    uint32_t (*blur_alpha)(void*,uint32_t original,uint32_t ordinary,uint32_t letterboxed);
    void (*blur_update)(void*,double now,uint32_t enabled,int32_t mode,uint32_t cut,Re3EffectsBlurFrame*);
    void (*blur_weights)(void*,double tint,double overlay,double motion,double seconds,Re3EffectsBlurWeights*);
    void (*blur_reset)(void*);
    void (*reset)(void*);
} Re3EffectsService;
#endif
