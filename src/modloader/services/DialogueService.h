#ifndef RE3_DIALOGUE_SERVICE_H
#define RE3_DIALOGUE_SERVICE_H
#include "MenuService.h"
/* Engine-thread-only. Borrowed text/paths last for the callback. Native scene,
 * camera, clump and audio ownership stays in DialogueHost; no native pointers
 * cross this versioned interface. Policy owns explicit GXT-key attribution. */
typedef struct Re3DialogueFrame {
 uint32_t size,time_ms,paused,hidden,cinematic;float width,height;
 const uint16_t* text;const char* scene;uint32_t scene_ms,channel,gameplay_ui; /* layout: 0 cutscene corner, 1 HUD-safe gameplay */
} Re3DialogueFrame;
typedef struct Re3DialogueHost {
 uint32_t size;void* user;const Re3MenuHost* canvas;
 uint32_t (*portrait)(void*,const char* speaker,float seconds,float activity,float left,float top,float scale);
 void (*keys)(void*,const uint16_t* word,uint32_t length,float interval_seconds);
 float (*portrait_width)(void*,const char* speaker);
 uint64_t (*font_image)(void*,Re3MenuImage*); /* Copied live fonts/font3 artwork, shared with the money HUD. */
} Re3DialogueHost;
typedef struct Re3DialogueService {
 uint32_t size,version;void* user;
 void (*note)(void*,const char* key,const uint16_t* text,uint32_t duration_ms);
 uint32_t (*draw)(void*,const Re3DialogueHost*,const Re3DialogueFrame*);
 void (*audio)(void*,const char* name,uint32_t time_ms);
 void (*reset)(void*);
 void (*release)(void*);
 uint32_t (*carjack)(void*,uint32_t time_ms);
 uint32_t (*phone_scene)(void*,const char* scene);
 uint32_t (*reply)(void*,const Re3DialogueHost*,const char* trigger,uint32_t now);
} Re3DialogueService;
#endif
