#ifndef RE3_GESTURE_SERVICE_H
#define RE3_GESTURE_SERVICE_H
#include <stdint.h>
/* Engine-thread only. Copied facts and callback tables. Actor tokens are opaque,
 * never dereferenced by modules; the host validates pool generation AND identity.
 * Enumerated facts are borrowed only for the duration of the consumer call. */
enum Re3GestureActorKind { RE3_GESTURE_PED=0, RE3_GESTURE_VEHICLE=1 };
enum Re3GestureFacts {
    RE3_GESTURE_PLAYER=1, RE3_GESTURE_CLUMP=2, RE3_GESTURE_ALIVE=4,
    RE3_GESTURE_IN_CONTROL=8, RE3_GESTURE_IN_VEHICLE=16,
    RE3_GESTURE_AIRBORNE=32, RE3_GESTURE_LANDING=64,
    RE3_GESTURE_ATTACKING=128, RE3_GESTURE_AIMING=256,
    RE3_GESTURE_RESTORING_GUN=512, RE3_GESTURE_ANIMATION=1024
};
enum Re3GestureBlock {
    RE3_GESTURE_MENU=1, RE3_GESTURE_PAUSED=2, RE3_GESTURE_CUTSCENE=4,
    RE3_GESTURE_WIDESCREEN=8, RE3_GESTURE_REPLAY=16,
    RE3_GESTURE_PHOTO=32, RE3_GESTURE_CONTROLS_DISABLED=64
};
typedef struct Re3GestureToken { int32_t reference; uint32_t kind; uint64_t identity; } Re3GestureToken;
typedef struct Re3GestureActor {
    Re3GestureToken token;
    float x,y,z;
    uint32_t flags;
    uint64_t animation;
} Re3GestureActor;
typedef struct Re3GestureFrame {
    uint32_t size,now,blocked,asset_ready;
    Re3GestureActor player;
} Re3GestureFrame;
typedef void (*Re3GestureConsumer)(void*,const Re3GestureActor*);
typedef struct Re3GestureAction {
    uint32_t size,look_ms;
    float heading,blend_speed;
} Re3GestureAction;
typedef struct Re3GestureHost {
    uint32_t size;
    void* user;
    uint32_t (*frame)(void*,Re3GestureFrame*);
    uint32_t (*actor)(void*,const Re3GestureToken*,Re3GestureActor*);
    void (*enumerate)(void*,Re3GestureConsumer,void*);
    uint32_t (*key_down)(void*,uint32_t);
    uint32_t (*line_of_sight)(void*,const Re3GestureActor*,const Re3GestureActor*);
    void (*request_asset)(void*);
    uint32_t (*begin)(void*,const Re3GestureToken*,const Re3GestureToken*,const Re3GestureAction*,int32_t*,uint64_t*);
    void (*restore)(void*,const Re3GestureToken*,int32_t,uint64_t animation,uint32_t cancel,float fade_speed);
    void (*help)(void*,const uint16_t*);
} Re3GestureHost;
typedef struct Re3GestureService {
    uint32_t size,version;
    void* user;
    void (*update)(void*,const Re3GestureHost*);
    uint32_t (*request)(void*,const Re3GestureHost*);
    void (*reset)(void*);
    /* Campaign UI owns this input claim; engine menu/pause facts are separate. */
    void (*capture_input)(void*,uint32_t);
} Re3GestureService;
#endif
