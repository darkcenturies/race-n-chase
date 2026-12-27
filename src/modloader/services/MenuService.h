#ifndef RE3_MENU_SERVICE_H
#define RE3_MENU_SERVICE_H
#include <stdint.h>
/* Engine-thread calls only. UTF-8 paths and UTF-16 labels are borrowed for the
 * call. Images/textures are opaque host leases; modules copy pixels into their
 * own allocation and release every lease before renderer/module shutdown.
 * No native menu/font/RenderWare objects or C++ allocation crosses the ABI. */
enum Re3MenuPageKind { RE3_MENU_OTHER=0, RE3_MENU_MAIN=1, RE3_MENU_PAUSE=2,
    RE3_MENU_PROFILES=3,RE3_MENU_NAME=4,RE3_MENU_NEW_CONFIRM=5,
    RE3_MENU_LOAD=6,RE3_MENU_DELETE=7,RE3_MENU_OPTIONS=8,RE3_MENU_QUIT=9,
    RE3_MENU_OLD_START=10,RE3_MENU_NONE=11,RE3_MENU_START_GAME=12 };
enum Re3MenuImageFlags { RE3_MENU_ORIGINAL=1 };
typedef struct Re3MenuColour { uint8_t r,g,b,a; } Re3MenuColour;
typedef struct Re3MenuImage { uint32_t size,width,height,stride; } Re3MenuImage;
typedef struct Re3MenuQuad { float left,top,right,bottom,u0,v0,u1,v1; Re3MenuColour colour; } Re3MenuQuad;
typedef struct Re3MenuTriangle { float x1,y1,x2,y2,x3,y3;Re3MenuColour colour; } Re3MenuTriangle;
typedef struct Re3MenuVertex {float x,y,u,v;Re3MenuColour colour;} Re3MenuVertex;
typedef struct Re3MenuText {
    uint32_t size; const uint16_t* text;
    float x,y,width,scale_x,scale_y; uint32_t alignment;
    Re3MenuColour colour;
} Re3MenuText;
typedef struct Re3MenuHost {
    uint32_t size,version;void* user;
    uint64_t (*image_open)(void*,const char* file,const char* texture,uint32_t flags,Re3MenuImage*);
    uint32_t (*image_read)(void*,uint64_t,uint8_t* pixels,uint32_t bytes,uint32_t stride);
    void (*image_close)(void*,uint64_t);
    uint64_t (*texture_create)(void*,const uint8_t*,uint32_t width,uint32_t height,uint32_t stride);
    void (*texture_close)(void*,uint64_t);
    void (*texture_draw)(void*,uint64_t,const Re3MenuQuad*);
    void (*rectangle)(void*,const Re3MenuQuad*);
    void (*native_text)(void*,const Re3MenuText*);
    const uint16_t* (*translate)(void*,const char*);
    void (*triangle)(void*,const Re3MenuTriangle*);
    /* At most six vertices, a triangle list. Zero texture means untextured. */
    void (*mesh)(void*,uint64_t texture,const Re3MenuVertex*,uint32_t count);
} Re3MenuHost;
typedef struct Re3MenuRow { const char* key;const uint16_t* text; } Re3MenuRow;
typedef struct Re3MenuFrame {
    uint32_t size,active,page_kind,pause_time_ms,language_american;
    float width,height,mouse_x,mouse_y,old_mouse_x,old_mouse_y;
    int32_t selected;uint32_t row_count;const Re3MenuRow* rows;
    const uint16_t* title;
    uint32_t presentation_flags;
} Re3MenuFrame;
enum Re3MenuPresentationFlags { RE3_MENU_TABLE=1,RE3_MENU_CONFIRM=2,RE3_MENU_MAP=4,RE3_MENU_SETTINGS=8,RE3_MENU_PLAYER_SETUP=16,RE3_MENU_MUTED_MOD=32 };
enum Re3MenuColourRole { RE3_MENU_TEXT=0,RE3_MENU_SELECTED=1,RE3_MENU_HEADER=2,
    RE3_MENU_DISABLED=3,RE3_MENU_ACCENT=4,RE3_MENU_HIGHLIGHT=5 };
typedef struct Re3MenuLayout {
    uint32_t size;
    float origin_x,position_scale_x,size_scale_x,scale_y;
    float body_top,row_step,body_scale_x,body_scale_y;
    float slider_left,slider_right;
} Re3MenuLayout;
typedef struct Re3MenuItem {
    uint32_t size;int32_t index;const char* key;
    const uint16_t* label;const uint16_t* value;
    float y;uint32_t selectable,disabled,slider;
} Re3MenuItem;
typedef struct Re3MenuSlider {
    uint32_t size;float x,y,left_height,right_height,width,progress,shadow_offset;
    uint32_t alpha;
} Re3MenuSlider;
typedef struct Re3MenuResult {
    uint32_t size,handled,mouse_hover,show_mouse;int32_t selected,hover_row;
} Re3MenuResult;
enum Re3MenuSetting { RE3_MENU_COLOURWAY,RE3_MENU_LOGO,RE3_MENU_TABS };
struct Re3MenuNavigationService;
typedef struct Re3MenuService {
    uint32_t size,version;void* user;
    uint32_t (*draw_root)(void*,const Re3MenuHost*,const Re3MenuFrame*,Re3MenuResult*);
    void (*renderer_release)(void*);
    uint32_t (*draw_background)(void*,const Re3MenuHost*,const Re3MenuFrame*);
    uint32_t (*layout)(void*,const Re3MenuFrame*,Re3MenuLayout*);
    void (*draw_frame)(void*,const Re3MenuFrame*);
    uint32_t (*draw_item)(void*,const Re3MenuFrame*,const Re3MenuItem*,Re3MenuResult*);
    float (*draw_message)(void*,const Re3MenuFrame*,const uint16_t*);
    uint32_t (*draw_slider)(void*,const Re3MenuSlider*,float* filled_x);
    Re3MenuColour (*colour)(void*,uint32_t role,Re3MenuColour original);
    int32_t (*setting)(void*,uint32_t);
    uint32_t (*set_setting)(void*,uint32_t,int32_t);
    const struct Re3MenuNavigationService* navigation;
    /* Current frame's logo cells, in physical screen coordinates; -1 if absent. */
    int32_t (*logo_at)(void*,float x,float y);
} Re3MenuService;
#endif
