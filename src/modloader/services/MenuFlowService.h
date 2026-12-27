#ifndef RE3_MENU_FLOW_SERVICE_H
#define RE3_MENU_FLOW_SERVICE_H
#include "MenuService.h"
enum Re3MenuButtons {RE3_MENU_BACK=1,RE3_MENU_LEFT=2,RE3_MENU_RIGHT=4,RE3_MENU_UP=8,
    RE3_MENU_DOWN=16,RE3_MENU_SELECT=32,RE3_MENU_ENTER=64,RE3_MENU_START=128,RE3_MENU_CLICK=256};
typedef struct Re3MenuFlowFacts {
    uint32_t size,page_kind,game_not_loaded,buttons;
    float width,height,mouse_x,mouse_y,old_mouse_x,old_mouse_y;
    int32_t selected;
} Re3MenuFlowFacts;
typedef struct Re3MenuFlowHost {
    uint32_t size,version;void* user;
    void (*edit_name)(void*,char* bytes,uint32_t capacity);
    const uint16_t* (*translate)(void*,const char*);
    uint32_t (*bind_save_directory)(void*,const char* absolute_directory);
} Re3MenuFlowHost;
typedef struct Re3MenuFlowModel {
    uint32_t size,managed,page_kind,row_count,name_keyboard,keyboard_cell;
    int32_t show_mouse;
} Re3MenuFlowModel;
typedef struct Re3MenuFlowCommand {
    uint32_t size,consumed,navigate,refresh_slots;
    int32_t show_mouse;
    char save_directory[240];
} Re3MenuFlowCommand;
typedef struct Re3MenuFlowService {
    uint32_t size,version;void* user;
    uint32_t (*prepare)(void*,const Re3MenuFlowHost*,const Re3MenuFlowFacts*,Re3MenuFlowModel*,Re3MenuFlowCommand*);
    uint32_t (*activate)(void*,uint32_t row,Re3MenuFlowCommand*);
    uint32_t (*input)(void*,const Re3MenuFlowFacts*,Re3MenuFlowCommand*);
    /* Caption storage is borrowed until the next prepare/input/activation. */
    const uint16_t* (*caption)(void*,const char* key);
    /* Authored English fallback, used only after text mods and GXT miss. */
    const uint16_t* (*fallback)(void*,const char* key);
} Re3MenuFlowService;
#endif
