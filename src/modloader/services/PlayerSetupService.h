#ifndef RE3_PLAYER_SETUP_SERVICE_H
#define RE3_PLAYER_SETUP_SERVICE_H
#include "MenuService.h"
/* Row labels and arrays are borrowed only for the synchronous call. Native
 * linked lists, skin/preview objects, input devices and application stay native. */
typedef struct Re3PlayerSetupRow {const char* key;const uint16_t* label;uint32_t selectable;Re3MenuColour colour;} Re3PlayerSetupRow;
typedef struct Re3PlayerSetupFrame {
 uint32_t size;Re3MenuFrame menu;
 float origin_x,content_width;
 int32_t selected,first;uint32_t count;const Re3PlayerSetupRow* rows;
 const char* applied;
 uint32_t show_mouse,pressed_up,pressed_down,alpha;
} Re3PlayerSetupFrame;
enum Re3PlayerSetupControl {RE3_SETUP_NONE=0,RE3_SETUP_ROW=1,RE3_SETUP_UP=2,RE3_SETUP_DOWN=3,RE3_SETUP_PAGE_UP=4,RE3_SETUP_PAGE_DOWN=5,RE3_SETUP_BACK=6};
typedef struct Re3PlayerSetupHit {uint32_t size,control;int32_t row;} Re3PlayerSetupHit;
/* Preview bounds use the same 640 by 480 reference space as menu layout. */
typedef struct Re3PlayerSetupLayout {uint32_t size,rows;float scroll_height;float preview_left,preview_top,preview_right,preview_bottom;} Re3PlayerSetupLayout;
typedef struct Re3PlayerSetupSelection {uint32_t size;int32_t selected,first;float scroll_margin;} Re3PlayerSetupSelection;
typedef struct Re3PlayerSetupZoomInput {uint32_t size,wheel_up,wheel_down,wheel_held,page_up,page_down,shoulder_in,shoulder_out;} Re3PlayerSetupZoomInput;
typedef struct Re3PlayerSetupService {
 uint32_t size,version;void* user;
 void (*layout)(void*,Re3PlayerSetupLayout*);
 uint32_t (*hit)(void*,const Re3PlayerSetupFrame*,Re3PlayerSetupHit*);
 uint32_t (*normalize)(void*,const Re3PlayerSetupRow*,uint32_t count,int32_t selected,int32_t first,int32_t direction,Re3PlayerSetupSelection*);
 uint32_t (*draw)(void*,const Re3MenuHost*,const Re3PlayerSetupFrame*);
 uint32_t (*zoom_input)(void*,const Re3PlayerSetupFrame*,const Re3PlayerSetupZoomInput*);
 float (*zoom)(void*);
} Re3PlayerSetupService;
#endif
