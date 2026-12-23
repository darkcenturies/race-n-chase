#ifndef RE3_FONT_SERVICE_H
#define RE3_FONT_SERVICE_H
#include "MenuService.h"
enum Re3FontScopeKind {RE3_FONT_DEFAULT=0,RE3_FONT_MENU=1,RE3_FONT_HUD=2,RE3_FONT_SUBTITLE=3,RE3_FONT_NOTICE=4,RE3_FONT_NUMERIC=5,RE3_FONT_HELP=6};
enum Re3FontImageKind {RE3_FONT_BANK=0,RE3_FONT_PAGER=1,RE3_FONT_HEADING=2,RE3_FONT_REFERENCE=3};
typedef struct Re3FontHost {
 uint32_t size,version;void* user;const Re3MenuHost* canvas;
 uint64_t (*image)(void*,uint32_t kind,Re3MenuImage*);
} Re3FontHost;
typedef struct Re3FontGlyph {
 uint32_t size,scope,style,glyph,time_ms;
 float x,y,scale_x,scale_y,screen_width,screen_height,shadow_x,shadow_y;
 Re3MenuColour colour,shadow_colour;
} Re3FontGlyph;
/* The host owns native token parsing, languages, metrics and font objects.
 * The module receives copied metrics and glyph facts, and owns copied artwork,
 * replacement metrics and draw policy. All calls are on the engine thread. */
typedef struct Re3FontService {
 uint32_t size,version;void* user;
 uint32_t (*initialise)(void*,const Re3FontHost*,int16_t* widths,uint32_t count);
 uint32_t (*metrics)(void*,const Re3FontHost*,uint32_t scope,int16_t* widths,uint32_t count);
 uint32_t (*glyph)(void*,const Re3FontHost*,const Re3FontGlyph*);
 void (*scale)(void*,uint32_t scope,float* x,float* y);
 int32_t (*select_style)(void*,uint32_t scope,int32_t original);
 void (*renderer_release)(void*);
 void (*theme)(void*,int32_t colourway);
} Re3FontService;
#endif
