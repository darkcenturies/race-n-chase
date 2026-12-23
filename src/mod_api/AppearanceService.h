#ifndef RE3_APPEARANCE_SERVICE_H
#define RE3_APPEARANCE_SERVICE_H
#include <stdint.h>
#include "CharacterService.h"
enum Re3AppearanceAssetKind { RE3_APPEARANCE_NONE=0,RE3_APPEARANCE_FILE=1,RE3_APPEARANCE_ARCHIVE=2 };
typedef struct Re3AppearanceAsset { uint32_t kind,rigid; char path[1024],entry[32]; } Re3AppearanceAsset;
typedef struct Re3AppearanceHost { uint32_t size; void* user; uint32_t (*present)(void*,const Re3AppearanceAsset*); } Re3AppearanceHost;
enum Re3AppearanceFlags {
    RE3_APPEARANCE_UNIFORM_TEXTURE=1,RE3_APPEARANCE_NAMED_TEXTURE=2,RE3_APPEARANCE_EMPTY_LIMBS=4,
    RE3_APPEARANCE_REMOVE_GUN=8,RE3_APPEARANCE_ALPHA_HEAD=16,RE3_APPEARANCE_GAZE=32,
    RE3_APPEARANCE_VALIDATE_TEXTURES=64,RE3_APPEARANCE_NATIVE_TEXTURE=128
};
typedef struct Re3AppearancePlan {
    uint32_t size,flags,bitmap;
    Re3AppearanceAsset model,model_textures,skin_texture,head_model,head_textures;
    char key[64],texture[64],texture_fallback[64],replace_texture[64],root_name[64];
    float gaze_pitch;
} Re3AppearancePlan;
typedef struct Re3AppearanceChoice { uint32_t size,visible,selectable,order; char key[64],label[96]; uint8_t r,g,b,a; } Re3AppearanceChoice;
typedef struct Re3AppearanceVertex { float x,y,z,u,v; } Re3AppearanceVertex;
typedef struct Re3AppearanceTriangle { uint16_t a,b,c,material; } Re3AppearanceTriangle;
typedef struct Re3PreviewKey { float x,y,z,w,time; } Re3PreviewKey;
typedef struct Re3PreviewAnimationHost {
    uint32_t size;void* user;
    uint32_t (*begin)(void*,uint32_t tracks);
    uint32_t (*track)(void*,uint32_t index,const char* name,const Re3PreviewKey*,uint32_t count);
} Re3PreviewAnimationHost;
typedef struct Re3PreviewBounds { float low,high,radius; } Re3PreviewBounds;
typedef struct Re3PreviewView { uint32_t size;float width,height,origin_x,content_width,window_x,window_y; Re3PreviewBounds bounds;float zoom; } Re3PreviewView;
/* Asset descriptors and copied mesh facts are synchronous. Native dictionaries,
 * images, clumps, streaming pools and animation associations stay host-owned. */
typedef struct Re3AppearanceService {
    uint32_t size,version;void* user;
    uint32_t (*builtin)(void*,const char*);
    uint32_t (*available)(void*,const Re3AppearanceHost*,const char*);
    uint32_t (*plan)(void*,const Re3AppearanceHost*,const char*,uint32_t preview,Re3AppearancePlan*);
    uint32_t (*choice)(void*,uint32_t index,Re3AppearanceChoice*);
    uint32_t (*describe)(void*,const char*,Re3AppearanceChoice*);
    uint32_t (*scene)(void*,const Re3AppearanceHost*,uint32_t operation,const char* model,const char* scene,const char* selected,Re3AppearancePlan*);
    uint32_t (*neck_faces)(void*,const Re3AppearanceVertex*,uint32_t,const Re3AppearanceTriangle*,uint32_t,uint16_t* kept,uint32_t capacity);
    uint32_t (*weapon_material)(void*,const char*);
    uint32_t (*single_sample)(void*);
    uint32_t (*preview_animation)(void*,const Re3PreviewAnimationHost*);
    float (*preview_step)(void*,float time,float seconds,float duration);
    uint32_t (*preview_place)(void*,const Re3PreviewView*,Re3CharacterVector*);
    uint32_t (*preview_head)(void*,const Re3CharacterMatrix* parent,const Re3CharacterMatrix* target,Re3CharacterMatrix* result,Re3CharacterPose* pose);
} Re3AppearanceService;
enum Re3AppearanceSceneOperation { RE3_APPEARANCE_SCENE_PLAYER=1,RE3_APPEARANCE_DEFAULT_ACTOR=2,RE3_APPEARANCE_ACCOMPLICE=3,RE3_APPEARANCE_SCENE_WEAPON=4,RE3_APPEARANCE_SCENE_HEAD=5 };
#endif
