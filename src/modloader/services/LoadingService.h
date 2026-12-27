#ifndef RE3_LOADING_SERVICE_H
#define RE3_LOADING_SERVICE_H
#include <stdint.h>
/* UTF-8 strings are borrowed until the next call to the same function.
 * The native host owns all TXD loading and rendering. */
typedef struct Re3LoadingService {
 uint32_t size,version;void* user;
 const char* (*next_screen)(void*);
 const char* (*resolve)(void*,const char* selected);
 uint32_t show_intro_movies;
} Re3LoadingService;
#endif
