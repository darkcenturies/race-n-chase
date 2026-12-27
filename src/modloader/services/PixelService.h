#ifndef RE3_PIXEL_SERVICE_H
#define RE3_PIXEL_SERVICE_H
#include <stdint.h>
typedef struct Re3PixelFrame {
    uint32_t size,version,valid,native_d3d9;
    void* device;
    uint64_t camera;
    uint32_t root_raster,perspective;
    float view[16],projection[16],eye[3],sun[3],far_clip;
    float wind,rain,fog,cloud,weather_mix;
    int32_t old_weather,new_weather;
    uint32_t hour,minute,second,water_found;
    float water;
    float sky_top[3],sky_bottom[3],sun_core[3],sun_corona[3],cloud_top[3],cloud_bottom[3],fog_colour[3];
    /* Optional tail: paused/scaled simulation time, never presentation time. */
    uint64_t simulation_ms;
    float directional[3];
    /* Optional weather handoff. Check size before reading past directional padding. */
    uint32_t weather_flags;
    float outdoor_visibility;
    /* Optional main-view movement in world metres. Zero means no sample. */
    uint32_t wake_source;
    float wake_position[3];
    /* Optional SA wind. World axes in metres per simulation second. */
#define RE3_PIXEL_WIND_VECTOR 1
    uint32_t wind_enabled;
    float wind_velocity[3];
    /* World-space channel root, flash envelope and stable geometry key. */
    float strike[3],flash;
    uint32_t strike_seed;
} Re3PixelFrame;
enum {
    RE3_WAKE_FOOT = 1, RE3_WAKE_VEHICLE = 2, RE3_WAKE_AIRCRAFT = 3,
    RE3_PIXEL_FOG = 1, RE3_PIXEL_RAIN = 2, RE3_PIXEL_SHELTER = 4,
    RE3_PIXEL_HANDLES_FOG = 24, RE3_PIXEL_HANDLES_RAIN = 25, RE3_PIXEL_STORM = 26,
    RE3_PIXEL_PARTICLE_KIND = 128 /* Add native particle ID. Zero preserves legacy behavior. */
};
typedef struct Re3PixelShadowRequest {
    uint32_t index,size;
    float eye[3],sun[3],radius;
} Re3PixelShadowRequest;
typedef struct Re3PixelVertex {float position[3];uint8_t colour[4];} Re3PixelVertex;
/* Synchronous borrowed COM resources. Host never retains these pointers. */
typedef struct Re3PixelMaterialCapture {
    uint32_t size;
    void* targets[3]; /* albedo/roughness, world normal/class, ambient */
    void* static_shader;
    void* skin_shader;
    void* pixel_shader;
    float prelight_gain;
    float ambient_gain;
} Re3PixelMaterialCapture;
/* World-space snapshot. id includes the pool generation and kind (RE3_WAKE_*).
 * Airliners report the wing midpoint and full nav-light span.
 * Axes are model right and forward. Dimensions are full metres, velocity m/s. */
typedef struct Re3PixelActor {
    uint32_t id,kind;
    float position[3],velocity[3],right[3],forward[3],width,length,height;
    /* Body collision spheres in model space (x,y,z,r). */
    uint32_t sphere_count;
    float spheres[32][4];
} Re3PixelActor;
enum { RE3_AIR_WHEEL=1, RE3_AIR_ROTOR=2, RE3_PIXEL_PARTICLES=1000, RE3_PIXEL_VAPOUR=96 };
typedef struct Re3PixelRotor {
    uint32_t id,kind;
    float centre[3],axis[3],forward[3];
    /* Wheel axis is road up, rotor axis is the wash direction. Slip
     * is signed by side and nonzero only for a spinning contact. */
    float radius,angle,slip;
} Re3PixelRotor;
enum { RE3_PIXEL_HYDRANT=1, RE3_PIXEL_CANNON=2 };
typedef struct Re3PixelSpray {
    uint32_t type;
    float position[3],velocity[3]; /* world units per native 20 ms step */
} Re3PixelSpray;
typedef struct Re3PixelDrop {
    float position[3],velocity[3],radius,opacity;
    uint32_t slot;
} Re3PixelDrop;
enum { RE3_PIXEL_WATER_DETAIL=1, RE3_PIXEL_WATER_SPRAY, RE3_PIXEL_WATER_SPLASH };
typedef struct Re3PixelHost {
    uint32_t size,version;
    void* user;
    void (*flush)(void*);
    void (*set_depth)(void*,void*);
    void (*release_cameras)(void*);
    uint32_t (*prepare_camera)(void*,const Re3PixelShadowRequest*,float* span);
    uint32_t (*capture_camera)(void*,uint32_t index,float matrix[16],uint32_t* casters);
    void (*end_capture)(void*);
    void (*log)(void*,const char*);
    /* Optional synchronous opaque triangle capability. No pointer is retained. */
    void (*triangles)(void*,const Re3PixelVertex*,uint32_t count);
    /* Optional synchronous model-local points/directions; no engine pointers escape. */
    uint32_t (*model_sources)(void*,const char*,float* positions,float* directions,uint32_t count);
    uint32_t (*prepare_spot)(void*,uint32_t index,uint32_t size,const float eye[3],const float axis[3],float range,float slope);

    /* Borrowed D3D9 target; draws only authored visible window-light overlays. */
    uint32_t (*capture_emission)(void*,void* target);
    uint32_t (*capture_materials)(void*,const Re3PixelMaterialCapture*);
    /* Optional engine-thread query. Nearest first, up to 64 within 80 m (420 m for airliners).
     * Includes the player on equal terms. Seated peds share their vehicle. Caller owns output. */
    uint32_t (*actors)(Re3PixelActor*,uint32_t capacity);
    uint32_t (*rotating_parts)(Re3PixelRotor*,uint32_t capacity);
    /* Optional world sweep for smoke. Returns contact point and outward normal. */
    uint32_t (*trace)(const float from[3],const float to[3],float result[6]);
    /* Static world only. A passing vehicle must never become part of the road. */
    uint32_t (*ground)(float x,float y,float z,float* height);
    /* Optional snapshot of active water emitters. Caller owns the buffer. */
    uint32_t (*sprays)(Re3PixelSpray*,uint32_t capacity);
    uint32_t (*particles)(uint32_t type,Re3PixelDrop*,uint32_t capacity);
    /* Optional borrowed IDirect3DTexture9 for this draw only. Do not retain or release. */
    void* (*water_texture)(uint32_t kind);
    /* Optional. Actual world-space splash, returns evaporated litres. */
    float (*evaporate)(float x,float y,float z,float litres);
    /* Optional. Borrowed D3D9 RGBA camera texture for this frame only.
     * Row vectors, camera-relative world position to mirrored clip space. */
    void* (*vehicle_reflection)(float level,float relativeVP[16]);
} Re3PixelHost;
/* D3D9 COM interfaces obey their native COM ownership contract. The module
 * retains a device reference while bound and releases it before renderer death.
 * Camera identifiers are tokens, not dereferenceable engine pointers.
 */
/* Short-lived world-space volumes borrowed for a single camera pass. */
typedef struct Re3PixelPuff {
    float centre[3],radius;
    float colour[3],density;
    float age_seconds,heat;
    uint32_t slot,born_ms;
} Re3PixelPuff;
typedef struct Re3PixelService {
    uint32_t size,version;
    void* user;
    void (*bind)(void*,const Re3PixelHost*,const Re3PixelFrame*);
    void* (*depth)(void*,uint64_t camera,void* native_surface);
    void (*begin_world)(void*);
    void (*background)(void*);
    uint32_t (*hide_clouds)(void*);
    void (*reset_lights)(void*);
    void (*light)(void*,uint32_t type,const float position[3],const float direction[3],float radius,float red,float green,float blue);
    void (*render)(void*);
    void (*release)(void*);
    float (*setting)(void*,uint32_t id); /* 0..14 original controls; 15 beams, 16 night profile; 17 prelight gain, 18 native beam replacement ready, 19 capture status, 20 surface status, 21 shadow maps ready, 22 opaque resolve enabled (17..22 read-only). */
    uint32_t (*set_setting)(void*,uint32_t id,float value);
    /* Optional opaque-stage resolve, before water, glass, coronas and particles. */
    void (*surface)(void*);
    /* Optional matched pair around native coronas. Keeps additive emission
     * unclipped until composition; synchronous, no host resources retained. */
    void (*begin_coronas)(void*);
    void (*end_coronas)(void*);
    /* Optional synchronous night irradiance for horizontal immediate-mode litter.
     * Position is world-space, visibility is sun/moon occlusion [0,1]. Returns
     * display-space RGB modulation [0,1], or zero to retain native rendering. */
    uint32_t (*sample_litter)(void*,const float position[3],float visibility,float colour[3]);
    void (*rain_after_blur)(void*);
    /* Optional. Zero leaves the host's sprite fallback enabled. */
    uint32_t (*smoke)(void*,const Re3PixelPuff*,uint32_t count);
    /* Null position requests prevailing wind, otherwise include local wakes. */
    uint32_t (*air)(void*,const float* position,float velocity[3]);
} Re3PixelService;
#endif
