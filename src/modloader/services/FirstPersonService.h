#ifndef RE3_FIRST_PERSON_SERVICE_H
#define RE3_FIRST_PERSON_SERVICE_H
#include <stdint.h>
/* Version 1 transfers values only; engine objects and RenderWare pointers never
 * cross the DLL boundary. The module owns the camera-effect state.
 */
typedef struct Re3FpVector {float x,y,z;} Re3FpVector;
typedef struct Re3FpBasis {Re3FpVector right,up,at;} Re3FpBasis;
enum Re3FpViewFlags {RE3_FP_PLAYER=1,RE3_FP_MAIN_CAMERA=2,RE3_FP_VIEW=4,RE3_FP_LOOK_BEHIND=8,RE3_FP_PHOTO=16};
typedef struct Re3FpPreferences {uint32_t size,recoil,cinematic;Re3FpVector offset;} Re3FpPreferences;
typedef struct Re3FpArmInput {
    uint32_t size,right;
    Re3FpVector shoulder,elbow,wrist,vehicle_right;
    float blend;
} Re3FpArmInput;
typedef struct Re3FpArmPose {
    Re3FpVector elbow,wrist;
    float upper_rotation[4],lower_rotation[4];
} Re3FpArmPose;
typedef struct Re3FirstPersonService {
    uint32_t size,version;
    void* user;
    void (*reset)(void* user);
    void (*shot)(void* user,float radians);
    float (*step)(void* user,float seconds,uint32_t enabled);
    float (*recoil)(void* user);
    uint32_t (*cinematic)(void* user,uint64_t entity,uint32_t active,
        const Re3FpBasis* head,Re3FpVector* front,Re3FpVector* up,float seconds);
    void (*offset)(void* user,uint32_t model,uint32_t skin_hash,uint32_t vehicle,Re3FpVector* value);
    void (*set_offset)(void* user,const Re3FpVector* value);
    void (*preferences)(void* user,Re3FpPreferences* value);
    void (*set_preferences)(void* user,const Re3FpPreferences* value);
    void (*side_recoil)(void* user,Re3FpVector* front,Re3FpVector* up);
    uint32_t (*hide_head)(void* user,uint32_t view_flags);
    const uint16_t* (*text)(void* user,const char* key);
    uint32_t (*material_alpha)(void* user,uint32_t model,uint32_t view_flags,uint32_t textured,
        const uint8_t rgba[4],uint8_t* alpha);
    uint32_t (*drive_by_arm)(void* user,const Re3FpArmInput*,Re3FpArmPose*);
    void (*drive_by_camera)(void* user,uint32_t model,uint32_t right,float window_distance,Re3FpVector* local);
} Re3FirstPersonService;
#endif
