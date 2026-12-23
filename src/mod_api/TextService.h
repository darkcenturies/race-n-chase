#ifndef RE3_TEXT_SERVICE_H
#define RE3_TEXT_SERVICE_H
#include <stdint.h>
/* Native Mod Loader FXT provider. Strings use the game's 16-bit character
 * encoding and remain borrowed/valid through host shutdown, including reloads.
 */
typedef struct Re3TextService {
    uint32_t size,version;
    void* user;
    const uint16_t* (*lookup)(void*,const char* key);
} Re3TextService;
#endif
