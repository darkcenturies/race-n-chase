#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "common.h"
#include "CollectionFeatures.h"
#include "PlayerSetupHost.h"
#include "MenuFlowHost.h"
#include "MenuFlowService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Frontend.h"
#include "frontendoption.h"
#include "Pad.h"
#include "Text.h"
#include "PCSave.h"
#include "Upstate.h"
#include "main.h"
#include "GameResourcePath.h"
#include <cstdlib>
#include <filesystem>
#include <array>
#include <algorithm>
#include <cstring>
extern wchar WideErrorString[25];
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3MenuFlowService* Service(){
    const auto* host=Re3GetModApi(1);if(!host)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(host->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(menu_flow) || !campaign->menu_flow)return nullptr;
    const auto* api=campaign->menu_flow;return api->size>=sizeof(*api) && api->version==1?api:nullptr;
}
int NativePage(uint32_t kind){
    switch(kind){
    case RE3_MENU_MAIN:return MENUPAGE_START_MENU;case RE3_MENU_PROFILES:return MENUPAGE_MOD_LIST;
    case RE3_MENU_NAME:return MENUPAGE_MOD_TEXT;case RE3_MENU_NEW_CONFIRM:return MENUPAGE_NEW_GAME_RELOAD;
    case RE3_MENU_LOAD:return MENUPAGE_CHOOSE_LOAD_SLOT;case RE3_MENU_DELETE:return MENUPAGE_CHOOSE_DELETE_SLOT;
    case RE3_MENU_OPTIONS:return MENUPAGE_OPTIONS;case RE3_MENU_QUIT:return MENUPAGE_EXIT;
    default:return -1;
    }
}
void Edit(void*,char* text,uint32_t size){if(text && size==21)CPad::EditString(text,21);}
const uint16_t* Translate(void*,const char* key){const auto* label=key?TheText.Get(key):nullptr;return label==WideErrorString?nullptr:reinterpret_cast<const uint16_t*>(label);}
uint32_t BindSave(void*,const char* directory){
    if(!directory)return 0;
    try{
        const auto path=std::filesystem::u8path(directory);wchar_t executable[32768]{};
        const auto length=GetModuleFileNameW(nullptr,executable,32768);if(!length || length>=32768)return 0;
        const char* configured=std::getenv("GTA_COLLECTION_USERFILES");
        const auto base=(configured && configured[0] ? std::filesystem::path(configured) :
            std::filesystem::path(executable).parent_path()/"userfiles")/"gta3d-campaign/profiles";
        const auto relative=gta2k_path::Relative(path,base);
        if(std::strlen(directory)>235 || relative.empty() || !relative.parent_path().empty() || !std::filesystem::is_directory(path) ||
           (GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT))return 0;
        const auto native=path.string();if(native.size()>235)return 0;C_PcSave::SetSaveDirectory(native.c_str());return 1;
    }catch(...){return 0;}
}
const Re3MenuFlowHost host{sizeof(host),1,nullptr,Edit,Translate,BindSave};
Re3MenuFlowFacts Facts(const CMenuManager& menu){
    return {sizeof(Re3MenuFlowFacts),Re3CampaignMenuKind(menu),menu.m_bGameNotLoaded?1u:0u,0,
        float(SCREEN_WIDTH),float(SCREEN_HEIGHT),float(menu.m_nMousePosX),float(menu.m_nMousePosY),float(menu.m_nMouseOldPosX),float(menu.m_nMouseOldPosY),menu.m_nCurrOption};
}
void Apply(CMenuManager& menu,const Re3MenuFlowCommand& command){
    if(command.navigate==RE3_MENU_START_GAME && menu.m_bGameNotLoaded){menu.DoSettingsBeforeStartingAGame();return;}
    // Namespace binding is acknowledged before the module publishes a profile.
    if(command.refresh_slots)PcSaveHelper.PopulateSlotInfo();
    const int target=NativePage(command.navigate);
    if(target>=0 && menu.m_nCurrScreen!=target){menu.m_nPrevScreen=menu.m_nCurrScreen;menu.m_nCurrScreen=target;menu.m_nCurrOption=0;menu.m_nMenuFadeAlpha=0;menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;}
    if(command.show_mouse>=0)menu.m_bShowMouse=command.show_mouse!=0;
}
void Activate(int8 action){
    if(action!=FEOPTION_ACTION_SELECT)return;
    if(const auto* api=Service()){
        auto& menu=FrontEndMenuManager;Re3MenuFlowCommand command{sizeof(command)};
        if(api->activate(api->user,uint32_t(menu.m_nCurrOption),&command))Apply(menu,command);
    }
}
using Entry=CMenuScreenCustom::CMenuEntry;
std::array<Entry,NUM_MENUROWS> original{};
std::array<CCFODynamic,8> callbacks;
bool replaced=false;
void Rows(CMenuManager& menu,const Re3MenuFlowModel& model){
    if(model.page_kind!=RE3_MENU_MAIN && model.page_kind!=RE3_MENU_PROFILES && model.page_kind!=RE3_MENU_NAME)return;
    if(!replaced){
        std::copy_n(aScreens[MENUPAGE_START_MENU].m_aEntries,NUM_MENUROWS,original.begin());
        for(auto& callback:callbacks)callback=CCFODynamic(nil,nil,nil,nil,Activate);
        replaced=true;
    }
    auto& screen=aScreens[menu.m_nCurrScreen];
    for(auto& entry:screen.m_aEntries)entry={};
    const auto count=(std::min)(model.row_count,8u);
    for(uint32_t i=0;i<count;++i){auto& entry=screen.m_aEntries[i];entry.m_Action=MENUACTION_CFO_DYNAMIC;
        std::memcpy(entry.m_EntryName,"VF_R0",6);entry.m_EntryName[4]=char('0'+i);entry.m_CFO=&callbacks[i];}
    if(model.page_kind==RE3_MENU_NAME){screen.m_aEntries[0]={MENUACTION_CHANGEMENU,"FEDS_TB",{nil,SAVESLOT_NONE,MENUPAGE_START_MENU}};}
    if(menu.m_nCurrOption>=int(count))menu.m_nCurrOption=0;
}
}
uint32_t Re3CampaignMenuKind(const CMenuManager& menu){
    switch(menu.m_nCurrScreen){
    case MENUPAGE_START_MENU:return RE3_MENU_MAIN;case MENUPAGE_PAUSE_MENU:return RE3_MENU_PAUSE;
    case MENUPAGE_MOD_LIST:return RE3_MENU_PROFILES;case MENUPAGE_MOD_TEXT:return RE3_MENU_NAME;
    case MENUPAGE_NEW_GAME:return RE3_MENU_OLD_START;case MENUPAGE_NONE:return RE3_MENU_NONE;
    case MENUPAGE_NEW_GAME_RELOAD:return RE3_MENU_NEW_CONFIRM;case MENUPAGE_CHOOSE_LOAD_SLOT:return RE3_MENU_LOAD;
    case MENUPAGE_CHOOSE_DELETE_SLOT:return RE3_MENU_DELETE;case MENUPAGE_OPTIONS:return RE3_MENU_OPTIONS;
    case MENUPAGE_EXIT:return RE3_MENU_QUIT;default:return RE3_MENU_OTHER;
    }
}
void Re3PrepareCampaignMenu(CMenuManager& menu){
    static int previousPage=-999;if(menu.m_nCurrScreen!=previousPage){if(menu.m_nCurrScreen==MENUPAGE_SKIN_SELECT)Re3PlayerSetupEnter();if(menu.m_nCurrScreen==MENUPAGE_START_MENU)menu.m_bShowMouse=true;previousPage=menu.m_nCurrScreen;}
    const auto* api=Service();
    if(!api){if(replaced){std::copy(original.begin(),original.end(),aScreens[MENUPAGE_START_MENU].m_aEntries);replaced=false;}return;}
    const auto facts=Facts(menu);Re3MenuFlowModel model{sizeof(model)};Re3MenuFlowCommand command{sizeof(command)};
    if (!CollectionFeatures::GtaMenu()) {
        // Binding the active save profile belongs to the campaign even with the standard frontend.
        static bool bound = false;
        if (!bound && facts.game_not_loaded) {
            bound = api->prepare(api->user,&host,&facts,&model,&command) != 0;
            if (command.refresh_slots) PcSaveHelper.PopulateSlotInfo();
        }
        return;
    }
    if(api->prepare(api->user,&host,&facts,&model,&command)){Apply(menu,command);if(model.managed)Rows(menu,model);}
}
bool Re3CampaignMenuInput(CMenuManager& menu){
    if (!CollectionFeatures::GtaMenu()) return false;
    const auto* api=Service();if(!api)return false;
    auto facts=Facts(menu);auto* pad=CPad::GetPad(0);
    if(pad->GetEscapeJustDown() || pad->GetTriangleJustDown())facts.buttons|=RE3_MENU_BACK;
    if(pad->GetLeftJustDown() || pad->GetDPadLeftJustDown())facts.buttons|=RE3_MENU_LEFT;
    if(pad->GetRightJustDown() || pad->GetDPadRightJustDown())facts.buttons|=RE3_MENU_RIGHT;
    if(pad->GetUpJustDown() || pad->GetDPadUpJustDown())facts.buttons|=RE3_MENU_UP;
    if(pad->GetDownJustDown() || pad->GetDPadDownJustDown())facts.buttons|=RE3_MENU_DOWN;
    if(pad->GetCrossJustDown())facts.buttons|=RE3_MENU_SELECT;
    if(pad->GetEnterJustDown())facts.buttons|=RE3_MENU_ENTER;
    if(pad->GetStartJustDown())facts.buttons|=RE3_MENU_START;
    if(pad->GetLeftMouseJustDown())facts.buttons|=RE3_MENU_CLICK;
    Re3MenuFlowCommand command{sizeof(command)};if(!api->input(api->user,&facts,&command))return false;Apply(menu,command);return command.consumed!=0;
}
const uint16_t* Re3CampaignMenuCaption(const char* key){
    if(!key || std::strncmp(key,"VF_",3))return nullptr;
    const auto* api=Service();return api?api->caption(api->user,key):nullptr;
}

const uint16_t* Re3CampaignTextFallback(const char* key){
    const auto* api=Service();return key && api && api->fallback?api->fallback(api->user,key):nullptr;
}
