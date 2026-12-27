#ifndef RE3_GALLERY_SERVICE_H
#define RE3_GALLERY_SERVICE_H
#include "MenuService.h"
enum Re3GalleryButtons {RE3_GALLERY_BACK=1,RE3_GALLERY_SELECT=2,RE3_GALLERY_REFRESH=4,RE3_GALLERY_LEFT=8,RE3_GALLERY_RIGHT=16,RE3_GALLERY_UP=32,RE3_GALLERY_DOWN=64,RE3_GALLERY_CLICK=128};
typedef struct Re3GalleryFrame {
 uint32_t size;Re3MenuFrame menu;float origin_x,content_width;
 uint32_t input_enabled,show_mouse,alpha,buttons;
} Re3GalleryFrame;
/* PNG decoding runs on a module-owned CPU worker. Canvas leases are created and
 * released on the engine thread; module stop joins the worker before unloading. */
typedef struct Re3GalleryService {
 uint32_t size,version;void* user;
 uint32_t (*input)(void*,const Re3GalleryFrame*);
 uint32_t (*draw)(void*,const Re3MenuHost*,const Re3GalleryFrame*);
 void (*renderer_release)(void*);
 const char* (*title_key)(void*);
} Re3GalleryService;
#endif
