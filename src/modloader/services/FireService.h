#ifndef RE3_FIRE_SERVICE_H
#define RE3_FIRE_SERVICE_H
#include <stdint.h>
#include "MenuService.h"
/* Values and generation-bearing object pool handles only. The engine owns all
 * textures, particle lists, emitters and world primitives. Borrowed calls are
 * synchronous on the engine thread; no native C++ objects cross this ABI. */
enum Re3FireParticleType { RE3_P_WHEEL_DIRT=2,RE3_P_FLAME=10,RE3_P_FIREBALL=11,
 RE3_P_CARFLAME=21,RE3_P_ENGINE_STEAM=26,RE3_P_EXPLOSION_MEDIUM=33,RE3_P_EXPLOSION_LARGE=34,
 RE3_P_EXPLOSION_MFAST=35,RE3_P_EXPLOSION_LFAST=36,RE3_P_HELI_DUST=46,
 RE3_P_ENGINE_SMOKE=48,RE3_P_ENGINE_SMOKE2=49,RE3_P_CARFLAME_SMOKE=50,RE3_P_FIREBALL_SMOKE=51,
 RE3_P_COLLISION_DUST=54,RE3_P_EXHAUST=57,RE3_P_RUBBER_SMOKE=58,RE3_P_BURNINGRUBBER=59,RE3_P_COUNT=69 };
enum Re3FireImage { RE3_FIRE_FLAME_IMAGE=1,RE3_FIRE_SCORCH_IMAGE=2 };
typedef struct Re3FirePoint {float x,y,z;} Re3FirePoint;
typedef struct Re3FireColour {uint8_t red,green,blue,alpha;} Re3FireColour;
typedef struct Re3FireProfile {
 uint32_t size,type,Flags;
 float m_fCreateRange,m_fDefaultInitialRadius,m_fExpansionRate,m_fGravitationalAcceleration;
 int32_t m_nFrictionDecceleration,m_nLifeSpan;
 uint32_t m_nLifeSpanErrorShape;
 int32_t m_nFadeToBlackTime,m_nFadeToBlackAmount,m_nFadeAlphaInitialIntensity,m_nFadeAlphaTime,m_nFadeAlphaAmount;
 int32_t m_nStartAnimationFrame,m_nFinalAnimationFrame,m_nAnimationSpeed;
 Re3FireColour m_RenderColouring;
} Re3FireProfile;
typedef struct Re3FireParticle {
 uint32_t size,type;Re3FirePoint position,velocity;float radius,expansion;
 Re3FireColour colour;int32_t alpha,intensity,rotation,animation_timer;
} Re3FireParticle;
typedef struct Re3FireObject {
 uint32_t size,now,scorched,temporary,stationary,visible,in_water;
 int32_t handle;Re3FirePoint position,velocity;
} Re3FireObject;
typedef struct Re3FireEmission {uint32_t size,type,life;Re3FirePoint position,velocity;float radius,expansion;uint32_t alpha,exact,use_colour;Re3FireColour colour;} Re3FireEmission;
typedef struct Re3FireLight {uint32_t size;Re3FirePoint position;float radius,red,green,blue;} Re3FireLight;
typedef struct Re3FireShadow {
 uint32_t size,permanent,life;uint64_t texture;Re3FirePoint position;
 float front_x,front_y,side_x,side_y,draw_distance;uint32_t intensity,red,green,blue;
} Re3FireShadow;
typedef struct Re3FireVertex {Re3FirePoint position;float u,v;Re3FireColour colour;} Re3FireVertex;
typedef void (*Re3FireParticleVisitor)(void*,const Re3FireParticle*);
typedef struct Re3FireHost {
 uint32_t size,version;void* user;const Re3MenuHost* images;
 uint64_t (*builtin_image)(void*,uint32_t,Re3MenuImage*);
 uint64_t (*texture_create)(void*,const uint8_t*,uint32_t width,uint32_t height,uint32_t stride);
 void (*texture_close)(void*,uint64_t);
 uint32_t (*bind)(void*,uint32_t type,const uint64_t*,uint32_t count);
 void (*clear_particles)(void*,const uint32_t*,uint32_t count);
 uint32_t (*object)(void*,int32_t handle,Re3FireObject*);
 void (*emit)(void*,const Re3FireEmission*);
 void (*visit_particles)(void*,uint32_t type,Re3FireParticleVisitor,void*);
 uint32_t (*ground)(void*,const Re3FirePoint*,float* z);
 void (*light)(void*,const Re3FireLight*);
 void (*shadow)(void*,const Re3FireShadow*);
 void (*quad)(void*,uint32_t native_texture,const Re3FireVertex* four_vertices);
 uint32_t (*random)(void*);
} Re3FireHost;
typedef struct Re3FireService {
 uint32_t size,version;void* user;
 void (*adapt)(void*,Re3FireProfile*,uint32_t count);
 void (*bind)(void*,const Re3FireHost*,Re3FireProfile*,uint32_t count);
 void (*release)(void*);
 void (*prepare)(void*,const Re3FireHost*,Re3FireParticle*);
 uint32_t (*profile)(void*,uint32_t);
 uint32_t (*solid)(void*,uint32_t);
 int32_t (*intensity)(void*,uint32_t,int32_t,int32_t);
 uint32_t (*light_enabled)(void*);
 void (*start_explosion)(void*,const Re3FireHost*,uint32_t slot,const Re3FirePoint*,uint32_t now,uint32_t delay);
 void (*update)(void*,const Re3FireHost*,uint32_t now,uint32_t paused,uint32_t phase);
 void (*render)(void*,const Re3FireHost*,uint32_t now,const Re3FirePoint* camera);
 uint32_t (*fire_light)(void*,const Re3FireHost*,const Re3FirePoint*,float strength,float flicker);
 void (*attach)(void*,const Re3FireHost*,const Re3FireObject*);
 void (*detach)(void*,int32_t handle);
 void (*reset)(void*);
 int32_t (*style)(void*);
 uint32_t (*select_style)(void*,const Re3FireHost*,int32_t,Re3FireProfile*,uint32_t count);
 uint64_t (*particle_texture)(void*,const Re3FireHost*,const char* name);
 void (*exhaust_position)(void*,uint32_t excluded,const Re3FirePoint* min,const Re3FirePoint* max,Re3FirePoint* position);
 float (*corona_size)(void*,uint32_t kind,float original);
 uint32_t (*corona_texture)(void*,uint32_t original);
 void (*weapon_blast)(void*,const Re3FireHost*,uint32_t mine,const Re3FirePoint*,float camera_distance,const Re3FireColour*,const Re3FireColour*);
 void (*vehicle_light)(void*,const Re3FireHost*,const Re3FirePoint*,uint32_t now);
} Re3FireService;
#endif
