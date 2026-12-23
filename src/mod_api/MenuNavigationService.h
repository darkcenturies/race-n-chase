#ifndef RE3_MENU_NAVIGATION_SERVICE_H
#define RE3_MENU_NAVIGATION_SERVICE_H
#include "MenuService.h"
enum Re3MenuNavigationPage {RE3_NAV_NONE,RE3_NAV_PLAY,RE3_NAV_STATS,RE3_NAV_BRIEFS,RE3_NAV_CONTROLS,RE3_NAV_AUDIO,RE3_NAV_DISPLAY,RE3_NAV_GRAPHICS,RE3_NAV_LANGUAGE,RE3_NAV_MAP,RE3_NAV_PLAYER,RE3_NAV_GALLERY,RE3_NAV_QUIT};
enum Re3MenuNavigationButtons {RE3_NAV_CLICK=1,RE3_NAV_PREVIOUS=2,RE3_NAV_NEXT=4};
typedef struct Re3MenuNavigationFrame {
 uint32_t size,page,parent,game_loaded,save_dialog,show_mouse,buttons;
 Re3MenuFrame menu;
} Re3MenuNavigationFrame;
typedef struct Re3MenuNavigationCommand {uint32_t size,consumed,target,show_mouse;} Re3MenuNavigationCommand;
typedef struct Re3MenuNavigationService {
 uint32_t size,version;void* user;
 uint32_t (*input)(void*,const Re3MenuNavigationFrame*,Re3MenuNavigationCommand*);
 void (*draw)(void*,const Re3MenuHost*,const Re3MenuNavigationFrame*);
 uint32_t (*background)(void*,const Re3MenuHost*,const Re3MenuFrame*);
 void (*release)(void*);
} Re3MenuNavigationService;
#endif
