#ifndef RE3_CAMPAIGN_SERVICE_H
#define RE3_CAMPAIGN_SERVICE_H
#include <stdint.h>
#include <stddef.h>
#include "TimingService.h"
#include "WorldService.h"
#include "IndustryService.h"
#include "BehaviorService.h"
#include "SpatialService.h"
#include "GestureService.h"
#include "EnvironmentService.h"
#include "TimecycleService.h"
#include "AnimationService.h"
#include "MaterialService.h"
#include "MenuService.h"
#include "MenuAudioService.h"
#include "MenuFlowService.h"
#include "HudService.h"
#include "FontService.h"
#include "EffectsService.h"
#include "VehicleShapeService.h"
#include "CharacterService.h"
#include "FireService.h"
#include "RadioService.h"
#include "AppearanceService.h"
#include "DarkelService.h"
#include "ShadowService.h"
#include "SmaaService.h"
#include "BuskerService.h"
#include "PipelineService.h"
#include "LoadingService.h"
#include "GirlsService.h"
#include "PlayerSetupService.h"
#include "PoliceService.h"
#include "MapService.h"
#include "MissionFlowService.h"
#include "ScriptAreaService.h"
#include "GalleryService.h"
#include "SettingsService.h"
#include "TrainerService.h"
#include "TutorialService.h"
#include "TripSkipService.h"
#include "SampleBankService.h"
#include "DialogueService.h"
/* Version 1. Strings/text are borrowed until module unload. Resolved file paths
 * are borrowed until the next resolve call and must be copied by the host.
 */
typedef struct Re3CampaignOpeningInput {
    uint32_t size,mission;
    int32_t relative_ip,hour,minute;
    char name[8];
} Re3CampaignOpeningInput;
typedef struct Re3CampaignOpeningOutput {
    uint32_t size;
    float health,armour;
    int32_t hour,minute;
    uint32_t hospital_free,jail_free;
} Re3CampaignOpeningOutput;
typedef struct Re3CampaignPassengerBinding {
    uint32_t size;
    int32_t ped_variable,vehicle_variable;
} Re3CampaignPassengerBinding;
typedef struct Re3CampaignService {
    uint32_t size,version;
    void* user;
    const char* (*world_dat)(void*);
    const char* (*cull_cache)(void*);
    const char* (*map)(void*);
    const char* (*save_namespace)(void*);
    const char* (*save_directory)(void*);
    const char* (*resolve)(void*,const char*);
    uint32_t save_bytes;
    void (*reset_traits)(void*);
    void (*match_model)(void*,const char*,int32_t);
    uint32_t (*model_trait)(void*,int32_t,int32_t);
    const uint16_t* (*text)(void*,const char*);
    uint32_t (*opening)(void*,const Re3CampaignOpeningInput*,Re3CampaignOpeningOutput*);
    uint32_t (*hospital_reward)(void*,int32_t level,uint32_t already_granted);
    float new_player_armour;
    const char* application_name;
    const char* product_version;
    const Re3TimingService* timing;
    uint32_t (*opening_passenger)(void*,const Re3CampaignOpeningInput*,Re3CampaignPassengerBinding*);
    const Re3WorldService* world;
    const Re3BehaviorService* behavior;
    const Re3SpatialService* spatial;
    const Re3GestureService* gesture;
    const Re3EnvironmentService* environment;
    const Re3TimecycleService* timecycle;
    const Re3AnimationService* animation;
    const Re3MaterialService* materials;
    const Re3MenuService* menu;
    const Re3MenuAudioService* menu_audio;
    const Re3MenuFlowService* menu_flow;
    const Re3HudService* hud;
    const Re3FontService* fonts;
    const Re3EffectsService* effects;
    const Re3VehicleShapeService* vehicle_shape;
    const Re3CharacterService* characters;
    const Re3FireService* fire;
    const Re3RadioService* radio;
    const Re3AppearanceService* appearances;
    const Re3DarkelService* darkel;
    const Re3ShadowService* shadows;
    const Re3SmaaService* smaa;
    const Re3BuskerService* buskers;
    const Re3PipelineService* pipeline;
    const Re3LoadingService* loading;
    const Re3GirlsService* girls;
    const Re3PlayerSetupService* player_setup;
    const Re3PoliceService* police;
    const Re3MapService* map_ui;
    const Re3MissionFlowService* mission_flow;
    const Re3ScriptAreaService* script_areas;
    const Re3GalleryService* gallery;
    const Re3SettingsService* settings;
    const Re3TrainerService* trainer;
    const Re3TutorialService* tutorials;
    const Re3TripSkipService* trip_skip;
    const Re3SampleBankService* sample_bank;
    /* Optional cross-module scene fact; absent from older campaign modules. */
    uint32_t (*opening_bank_scene)(void*);
    /* Return nonzero to suppress ambient police or roadblocks at a position. */
    uint32_t (*suppress_police_spawn)(void*,float x,float y,float z,uint32_t roadblock);
    /* Optional world visibility policy. Return zero to omit this static entity
     * from this frame; the host retains entity ownership and streaming state. */
    uint32_t (*world_entity_visible)(void*,int32_t model,float x,float y,float z);
    const Re3DialogueService* dialogue;
    const Re3IndustryService* industry;
} Re3CampaignService;
/* Request only the last field a consumer reads. A newer appended capability
 * must not disable existing consumers of an older compatible service prefix. */
#define RE3_CAMPAIGN_BYTES_THROUGH(member) (offsetof(Re3CampaignService,member)+sizeof(((Re3CampaignService*)0)->member))
#endif
