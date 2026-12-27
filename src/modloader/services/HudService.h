#ifndef RE3_HUD_SERVICE_H
#define RE3_HUD_SERVICE_H
#include "MenuService.h"
/* Engine thread only. Canvas leases are released before renderer shutdown.
 * Facts contain no native object pointers. Pixel transforms operate on copied
 * RGBA bytes and never change the game's source texture. Native enum domains
 * are translated by the adapter to these semantic roles. */
enum Re3HudImageRole { RE3_HUD_FONT=0,RE3_HUD_WEAPON=1 };
/* Weapon icon indices are the pinned inventory order: unarmed, bat, Colt,
 * Uzi, shotgun, AK47, M16, sniper, rocket, flamethrower, Molotov, grenade,
 * detonator (0..12). This excludes non-inventory damage/vehicle weapon IDs. */
enum Re3HudPixelRole { RE3_HUD_RADAR_PIXELS=0,RE3_HUD_WAYPOINT_PIXELS=1 };
enum Re3HudColourRole { RE3_HUD_OBJECTIVE=0,RE3_HUD_CUE=1,RE3_HUD_MISSION_GPS=2,
 RE3_HUD_WAYPOINT=3,RE3_HUD_WAYPOINT_GPS=4,RE3_HUD_ARROW=5,RE3_HUD_MONEY=6,RE3_HUD_WORLD_ARROW=7 };
enum Re3HudLabelRole {RE3_HUD_RADIO_LABEL=0,RE3_HUD_VEHICLE_LABEL=1,RE3_HUD_LOCATION_LABEL=2,RE3_HUD_VEHICLE_BANNER=3};
typedef struct Re3HudVertex { float x,y;Re3MenuColour colour; } Re3HudVertex;
typedef struct Re3HudPursuer { float x,y,z;uint32_t kind; } Re3HudPursuer;
typedef struct Re3HudHost {
 uint32_t size,version;void* user;const Re3MenuHost* canvas;
 uint64_t (*image_builtin)(void*,uint32_t role,int32_t index,Re3MenuImage*);
 void (*triangles)(void*,const Re3HudVertex*,uint32_t count);
 uint32_t (*pursuer)(void*,uint32_t index,Re3HudPursuer*);
 uint32_t (*line_of_sight)(void*,float x,float y,float z,float target_x,float target_y,float target_z);
} Re3HudHost;
typedef struct Re3HudFrame {
 uint32_t size,time_ms,paused,player_present;float width,height;
 float health,armour,x,y,z;int32_t money,hour,minute,weapon,ammo;
 uint32_t frenzy,health_flash,armour_flash,jail_free,hospital_free;
 uint32_t wanted,wanted_changed_ms,ignored;
 uint32_t location_banner,vehicle_banner;
 uint32_t in_vehicle;
 /* Borrowed UTF-8 asset paths/names for this draw only. Zero variant uses the
  * original inventory icon; native objects never cross the interface. */
 uint32_t weapon_variant;const char* weapon_icon_file;const char* weapon_icon_name;
} Re3HudFrame;
typedef struct Re3HudStyle {
 uint32_t size,active,palette_key;float radar_left,radar_top,radar_width,radar_height;
 Re3MenuColour radar_background;uint32_t waypoint_tint;
} Re3HudStyle;
typedef struct Re3HudDestination {int32_t slot;uint32_t generation,mission_target,waypoint;float x,y;} Re3HudDestination;
typedef struct Re3HudNavigation {
 uint32_t size,frame_id,dying,cutscene,replay,menu,photo,in_vehicle,entering,exiting,on_mission;
 float forward_x,forward_y,seconds;
 Re3HudFrame hud;uint32_t target_count;const Re3HudDestination* targets;
} Re3HudNavigation;
enum Re3PauseCommand {RE3_PAUSE_UNCHANGED=0,RE3_PAUSE_BEGIN=1,RE3_PAUSE_END=2};
typedef struct Re3HudOverlayFrame {
 uint32_t size,menu,player,code_pause,user_pause,photo,pause_pressed;
 float width,height;double monotonic_seconds;uint32_t cutscene,cutscene_logos;
} Re3HudOverlayFrame;
typedef struct Re3HudSubtitleInput {
 uint32_t size,cinematic,lines;float width,height,scale_x,scale_y,font_scale_y;
} Re3HudSubtitleInput;
typedef struct Re3HudSubtitleLayout {uint32_t size,centred;float x,y,width,right;} Re3HudSubtitleLayout;
typedef struct Re3HudService {
 uint32_t size,version;void* user;
 uint32_t (*draw_status)(void*,const Re3HudHost*,const Re3HudFrame*);
 uint32_t (*draw_wanted)(void*,const Re3HudHost*,const Re3HudFrame*);
 uint32_t (*style)(void*,const Re3HudFrame*,Re3HudStyle*);
 uint32_t (*transform_pixels)(void*,uint32_t role,uint8_t*,uint32_t width,uint32_t height,uint32_t stride);
 uint32_t (*colour)(void*,uint32_t role,uint32_t original_rgba);
 uint32_t (*blip_visible)(void*,uint32_t time_ms);
 void (*draw_dot)(void*,const Re3HudHost*,float x,float y,float screen_height);
 uint32_t (*radar_mask)(void*,const Re3HudStyle*,float* xy,uint32_t capacity);
 float (*help_top)(void*,const Re3HudFrame*,float original);
 void (*draw_navigation)(void*,const Re3HudHost*,const Re3HudNavigation*);
 uint32_t (*draw_label)(void*,const Re3HudHost*,const Re3HudFrame*,uint32_t role,const uint16_t*,uint32_t alpha);
 void (*renderer_release)(void*);
 void (*reset)(void*);
 uint32_t (*pause_update)(void*,const Re3HudOverlayFrame*);
 uint32_t (*pause_reset)(void*,uint32_t menu_active);
 void (*draw_overlay)(void*,const Re3HudHost*,const Re3HudOverlayFrame*);
 uint32_t (*draw_loading)(void*,const Re3HudHost*,float width,float height,float progress);
 uint32_t (*fps_setting)(void*,int32_t setting); /* -1 queries, 0/1 changes and saves. */
 uint32_t (*subtitle_layout)(void*,const Re3HudSubtitleInput*,Re3HudSubtitleLayout*);
 float (*help_wrap)(void*,const Re3HudFrame*,float original);
 int32_t (*wanted_setting)(void*,int32_t value); /* -1 queries, 0/1 changes and saves. */
 int32_t (*palette_setting)(void*,int32_t value); /* -1 queries, 0..3 changes and saves. */
 int32_t (*navigation_setting)(void*,uint32_t role,int32_t value); /* -1 queries, 0..6 changes and saves. */
} Re3HudService;
#endif
