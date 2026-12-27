#ifndef RE3_CHARACTER_SERVICE_H
#define RE3_CHARACTER_SERVICE_H
#include <stdint.h>
enum Re3CharacterResourceKind { RE3_CHARACTER_MODEL=1, RE3_CHARACTER_TEXTURE=2, RE3_CHARACTER_ANIMATION=3, RE3_CHARACTER_GRIP=4 };
enum Re3CharacterPairKind { RE3_CHARACTER_BODY=1, RE3_CHARACTER_HEAD=2, RE3_CHARACTER_TEXTURES=3 };
typedef struct Re3CharacterResourceHost {
    uint32_t size;
    void* user;
    /* Native Mod Loader/resource resolver. Copies a physical existing filename;
     * zero means no replacement. No engine object or filesystem handle escapes. */
    uint32_t (*lookup)(void*,uint32_t kind,const char* logical,char* result,uint32_t capacity);
} Re3CharacterResourceHost;
typedef struct Re3CharacterPair { uint32_t size; char model[1024],textures[1024]; } Re3CharacterPair;
typedef struct Re3CharacterVector { float x,y,z; } Re3CharacterVector;
typedef struct Re3CharacterMatrix { Re3CharacterVector right,up,at,position; } Re3CharacterMatrix;
typedef struct Re3CharacterPose { float x,y,z,w; Re3CharacterVector position; } Re3CharacterPose;
enum Re3SteeringFlags { RE3_STEERING_PLAYER=1,RE3_STEERING_DRIVING=2,RE3_STEERING_DRIVER=4,RE3_STEERING_DRIVEBY=8 };
typedef struct Re3SteeringFrame {
    uint32_t size,flags,count;
    int32_t model;
    float angle;
    Re3CharacterMatrix vehicle,bones[12];
    Re3CharacterVector palms[2];
} Re3SteeringFrame;
typedef struct Re3SteeringVertex { Re3CharacterVector position; uint8_t r,g,b,a; } Re3SteeringVertex;
typedef struct Re3SteeringMesh { uint32_t size,vertex_count,index_count; Re3SteeringVertex vertices[128]; uint16_t indices[512]; } Re3SteeringMesh;
enum Re3GripMode { RE3_GRIP_ANIMATE=1,RE3_GRIP_PREPARE=2,RE3_GRIP_PREVIEW=3,RE3_GRIP_SUPPORT=4 };
enum Re3GripFlags { RE3_GRIP_IN_VEHICLE=1,RE3_GRIP_DRIVEBY=2,RE3_GRIP_CUTSCENE=4 };
typedef struct Re3GripFrame { uint32_t size,flags; int32_t weapon; char root_name[64],model_name[64],scene[64]; } Re3GripFrame;
typedef struct Re3GripAnimation { char name[64]; float blend,time; } Re3GripAnimation;
typedef struct Re3GripBone { int32_t tag; Re3CharacterPose local; Re3CharacterMatrix world; } Re3GripBone;
/* Synchronous engine-thread calls. Inputs are copied values or borrowed strings
 * for this call only. The host owns native clumps, frame hierarchies, dictionaries
 * and HAnim storage; the module owns resource selection and authored pose policy. */
typedef struct Re3CharacterService {
    uint32_t size,version;
    void* user;
    uint32_t (*pair)(void*,const Re3CharacterResourceHost*,uint32_t kind,const char* name,Re3CharacterPair*);
    uint32_t (*animation)(void*,const Re3CharacterResourceHost*,const char* name,char* result,uint32_t capacity);
    uint32_t (*embedded_head)(void*,const char* frame_name);
    uint32_t (*bind_pose)(void*,const Re3CharacterMatrix*,Re3CharacterPose*,uint32_t count);
    uint32_t (*steering_bones)(void*,uint32_t flags,int32_t model);
    uint32_t (*steering_pose)(void*,const Re3SteeringFrame*,Re3CharacterMatrix* result,uint32_t capacity);
    uint32_t (*steering_wheel)(void*,int32_t model,float angle,Re3SteeringMesh*);
    void (*seat_offset)(void*,uint32_t flags,int32_t model,Re3CharacterVector*);
    uint32_t (*grips)(void*,const Re3CharacterResourceHost*,uint32_t mode,const Re3GripFrame*,Re3GripBone*,uint32_t count,const Re3GripAnimation*,uint32_t animations);
    uint32_t (*weapon_attachment)(void*,const Re3CharacterResourceHost*,const Re3GripFrame*,Re3CharacterMatrix*);
    uint32_t (*weapon_point)(void*,const Re3CharacterResourceHost*,const Re3GripFrame*,Re3CharacterVector*);
    int32_t (*scene_weapon)(void*,const Re3CharacterResourceHost*,const Re3GripFrame*);
} Re3CharacterService;
#endif
