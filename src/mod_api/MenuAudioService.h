#ifndef RE3_MENU_AUDIO_SERVICE_H
#define RE3_MENU_AUDIO_SERVICE_H
#include <stdint.h>
/* Stream zero remains owned by the native audio manager. Calls belong to the
 * engine thread; the host copies filenames and no decoder/stream crosses. */
typedef struct Re3MenuAudioHost {
    uint32_t size,version;void* user;
    uint32_t (*available)(void*);
    uint32_t (*opened)(void*);
    uint32_t (*position_ms)(void*);
    uint32_t (*length_ms)(void*);
    uint32_t (*open)(void*,const char* relative_file);
    void (*stop)(void*);
    void (*loop_forever)(void*);
    void (*seek)(void*,uint32_t);
    void (*start)(void*);
    void (*music_volume)(void*,uint32_t loading);
    void (*unpause)(void*);
} Re3MenuAudioHost;
typedef struct Re3MenuAudioService {
    uint32_t size,version;void* user;
    uint32_t (*service)(void*,const Re3MenuAudioHost*,uint32_t eligible,uint32_t radio_preview,uint32_t loading);
    uint32_t (*owns_stream)(void*);
    void (*stream_closed)(void*,uint32_t was_open,uint32_t position_ms);
    uint32_t (*select_track)(void*,int32_t track);
    int32_t (*selected_track)(void*);
} Re3MenuAudioService;
#endif
