#ifndef RE3_TIMECYCLE_SERVICE_H
#define RE3_TIMECYCLE_SERVICE_H
#include <stdint.h>
/* Host parses a fully validated copied table using its pinned native reader.
 * Reload calls load synchronously; no native table/allocator crosses the ABI. */
typedef struct Re3TimecycleHost {
    uint32_t size,game_loaded;
    void* user;
    void (*reload)(void*);
    void (*update)(void*);
} Re3TimecycleHost;
typedef struct Re3TimecycleService {
    uint32_t size,version;
    void* user;
    int32_t (*choice)(void*);
    uint32_t (*ready)(void*);
    uint32_t (*reloading)(void*);
    uint32_t (*load)(void*,uint8_t*,uint32_t capacity);
    uint32_t (*select)(void*,int32_t,const Re3TimecycleHost*);
    void (*reset)(void*);
} Re3TimecycleService;
#endif
