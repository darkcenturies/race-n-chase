#include "MenuNavigationHost.h"
#include "SettingsHost.h"
#include "common.h"
#include "CollectionFeatures.h"
#include "CollectionModMenu.h"
#include "MenuPresentationHost.h"
#include "MenuHost.h"
#include "MenuFlowHost.h"
#include "SettingsHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Frontend.h"
#include "Font.h"
#include "Text.h"
#include "Timer.h"
#include "AudioManager.h"
#include "DMAudio.h"
#include "main.h"
#include <cmath>
#include <algorithm>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3MenuService* Service(){
 if (!CollectionFeatures::GtaMenu()) return nullptr;

    const auto* api=Re3GetModApi(1);if(!api)return nullptr;
    const auto* campaign=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));
    if(!campaign || campaign->size<RE3_CAMPAIGN_BYTES_THROUGH(menu) || !campaign->menu)return nullptr;
    const auto* menu=campaign->menu;return menu->size>=sizeof(*menu) && menu->version==1?menu:nullptr;
}
Re3MenuFrame Frame(CMenuManager& menu,bool title=false){
    uint32_t flags=Re3SettingsPageActive()?RE3_MENU_SETTINGS:0;
    switch(menu.m_nCurrScreen){
    case MENUPAGE_STATS:case MENUPAGE_BRIEFS:case MENUPAGE_SKIN_SELECT:flags|=RE3_MENU_TABLE;break;
    case MENUPAGE_NEW_GAME_RELOAD:case MENUPAGE_LOAD_SLOT_CONFIRM:case MENUPAGE_DELETE_SLOT_CONFIRM:case MENUPAGE_SAVE_OVERWRITE_CONFIRM:case MENUPAGE_EXIT:flags|=RE3_MENU_CONFIRM;break;
#ifdef MENU_MAP
    case MENUPAGE_MAP:flags|=RE3_MENU_MAP;break;
#endif
    }
    if(menu.m_nCurrScreen==MENUPAGE_SKIN_SELECT)flags|=RE3_MENU_PLAYER_SETUP;
    return {sizeof(Re3MenuFrame),menu.GetIsMenuActive()?1u:0u,uint32_t(Re3CampaignMenuKind(menu)),CTimer::GetTimeInMillisecondsPauseMode(),menu.m_PrefsLanguage==CMenuManager::LANGUAGE_AMERICAN?1u:0u,
        float(SCREEN_WIDTH),float(SCREEN_HEIGHT),float(menu.m_nMousePosX),float(menu.m_nMousePosY),float(menu.m_nMouseOldPosX),float(menu.m_nMouseOldPosY),menu.m_nCurrOption,0,nullptr,
        title?(Re3SettingsPageTitle()?Re3SettingsPageTitle():reinterpret_cast<const uint16_t*>(TheText.Get(aScreens[menu.m_nCurrScreen].m_ScreenName))):nullptr,flags};
}
struct DrawScope {
    RwUInt32 test=0,write=0,alpha=0,src=0,dst=0,filter=0,address=0;RwRaster* raster=nullptr;
    decltype(CFont::Details) font=CFont::Details;
    DrawScope(){CFont::DrawFonts();
        RwRenderStateGet(rwRENDERSTATEZTESTENABLE,&test);RwRenderStateGet(rwRENDERSTATEZWRITEENABLE,&write);RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE,&alpha);
        RwRenderStateGet(rwRENDERSTATESRCBLEND,&src);RwRenderStateGet(rwRENDERSTATEDESTBLEND,&dst);RwRenderStateGet(rwRENDERSTATETEXTUREFILTER,&filter);RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS,&address);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);
        RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);
    }
    ~DrawScope(){CFont::DrawFonts();CFont::Details=font;
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)uintptr_t(test));RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)uintptr_t(write));RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)uintptr_t(alpha));
        RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)uintptr_t(src));RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)uintptr_t(dst));RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)uintptr_t(filter));RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)uintptr_t(address));RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);
    }
};
bool SliderAction(int action){switch(action){
    case MENUACTION_BRIGHTNESS:case MENUACTION_DRAWDIST:case MENUACTION_MUSICVOLUME:case MENUACTION_SFXVOLUME:case MENUACTION_MOUSESENS:
#ifdef EX_CONTROL
    case MENUACTION_LEFTDEADZONE:case MENUACTION_RIGHTDEADZONE:case MENUACTION_VIBRATIONFORCE:case MENUACTION_PADLOOKSENSX:case MENUACTION_PADAIMSENSX:case MENUACTION_PADLOOKSENSY:case MENUACTION_PADAIMSENSY:case MENUACTION_MOUSELOOKSENSX:case MENUACTION_MOUSEAIMSENSX:case MENUACTION_MOUSELOOKSENSY:case MENUACTION_MOUSEAIMSENSY:
#endif
#ifdef EX_FIRST_PERSON
    case MENUACTION_FOV_FP:
#endif
#ifdef CUSTOM_FRONTEND_OPTIONS
    case MENUACTION_CFO_SLIDER:
#endif
        return true;default:return false;}}
}
bool Re3CampaignMenuLayout(Re3MenuLayout& layout){
    const auto* service=Service();if(!service || !service->layout)return false;const auto frame=Frame(FrontEndMenuManager);layout.size=sizeof(layout);
    if(!service->layout(service->user,&frame,&layout))return false;
    layout.row_step=Re3SettingsRowStep(layout.row_step);
    return std::isfinite(layout.origin_x) && std::isfinite(layout.position_scale_x) && layout.position_scale_x>0 && std::isfinite(layout.size_scale_x) && layout.size_scale_x>0 && std::isfinite(layout.scale_y) && layout.scale_y>0;
}
bool Re3CampaignMenuLayoutActive(){Re3MenuLayout layout{};return Re3CampaignMenuLayout(layout);}
float Re3CampaignMenuX(float x){Re3MenuLayout layout{};return Re3CampaignMenuLayout(layout)?layout.origin_x+x*layout.position_scale_x:x;}
float Re3CampaignMenuSizeX(float x){Re3MenuLayout layout{};return Re3CampaignMenuLayout(layout)?x*layout.size_scale_x:x;}
float Re3CampaignMenuY(float y){Re3MenuLayout layout{};return Re3CampaignMenuLayout(layout)?y*layout.scale_y:y;}
bool Re3CampaignMenuBackground(CMenuManager& menu){
    const auto* service=Service();if(!service || !service->draw_background)return false;const auto frame=Frame(menu);DrawScope scope;
    if(!service->draw_background(service->user,Re3MenuCanvas(),&frame))return false;
    menu.m_nMenuFadeAlpha=255;return true;
}
void Re3CampaignMenuFrame(CMenuManager& menu){const auto* service=Service();if(!service || !service->draw_frame)return;const auto frame=Frame(menu,true);DrawScope scope;service->draw_frame(service->user,&frame);Re3MenuNavigationDraw(menu,frame);if(frame.presentation_flags&RE3_MENU_SETTINGS)Re3SettingsHelp(frame,Re3MenuCanvas());}
bool Re3CampaignMenuItem(CMenuManager& menu,int index,const unsigned short* label,const unsigned short* value,float y,bool selectable,bool disabled){
    const auto* service=Service();if(!service || !service->draw_item || index<0 || index>=NUM_MENUROWS)return false;
    auto frame=Frame(menu);const auto& native=aScreens[menu.m_nCurrScreen].m_aEntries[index];
    if(Re3SettingsModRowOff(menu,index))frame.presentation_flags|=RE3_MENU_MUTED_MOD;
    const Re3MenuItem item{sizeof(item),index,native.m_EntryName,label,value,y,selectable?1u:0u,disabled?1u:0u,SliderAction(native.m_Action)?1u:0u};
    Re3MenuResult result{sizeof(result)};DrawScope scope;
    if(!service->draw_item(service->user,&frame,&item,&result) || !result.handled)return false;
    CollectionModMenu::DrawMarks(native.m_EntryName, label, Re3CampaignMenuX(-2), Re3CampaignMenuY(y+3));
    if(result.mouse_hover && result.hover_row==index && selectable && !disabled){
        menu.m_nHoverOption=HOVEROPTION_RANDOM_ITEM;menu.m_nOptionMouseHovering=index;
        if(result.selected==index && result.show_mouse){if(menu.m_nCurrOption!=index)DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_NAVIGATION,0);menu.m_nCurrOption=index;menu.m_bShowMouse=true;}
    }return true;
}
float Re3CampaignMenuMessage(CMenuManager& menu,const unsigned short* text){const auto* service=Service();if(!service || !service->draw_message)return 0;const auto frame=Frame(menu);DrawScope scope;return service->draw_message(service->user,&frame,text);}
bool Re3CampaignMenuSlider(float x,float y,float left,float right,float width,float progress,float& filled){
    const auto* service=Service();if(!service || !service->draw_slider || !Re3CampaignMenuLayoutActive())return false;
    const Re3MenuSlider slider{sizeof(slider),x,y,left,right,width,progress,Re3CampaignMenuSizeX(2),255};DrawScope scope;return service->draw_slider(service->user,&slider,&filled)!=0;
}
bool Re3CampaignMenuSliderHover(CMenuManager& menu,float y,float progress,int increase,int decrease,int index,bool selectable){
    Re3MenuLayout layout{};if(!Re3CampaignMenuLayout(layout))return false;
    const float left=layout.slider_left,right=layout.slider_right,filled=left+(right-left)*std::clamp(progress,0.f,1.f),top=Re3CampaignMenuY(y-2),bottom=Re3CampaignMenuY(y+24);
    float ignored=0;const bool settings=Re3SettingsPageActive();Re3CampaignMenuSlider(left,settings?Re3CampaignMenuY(y+Re3SettingsTrack(0,0)):top,Re3CampaignMenuY(Re3SettingsTrack(layout.row_step*.1f,1)),Re3CampaignMenuY(Re3SettingsTrack(layout.row_step*.9f,1)),right-left,progress,ignored);
    if(selectable && index==menu.m_nCurrOption && menu.m_nMousePosX>=left && menu.m_nMousePosX<=right && menu.m_nMousePosY>=top && menu.m_nMousePosY<=bottom){
        const float gap=Re3CampaignMenuSizeX(3);if(menu.m_nMousePosX<filled-gap)menu.m_nHoverOption=decrease;else if(menu.m_nMousePosX>filled+gap)menu.m_nHoverOption=increase;
    }return true;
}
CRGBA Re3CampaignMenuColour(unsigned role,const CRGBA& original){
    const auto* service=Service();if(!service || !service->colour || !Re3CampaignMenuLayoutActive())return original;
    const auto value=service->colour(service->user,role,{original.r,original.g,original.b,original.a});return {value.r,value.g,value.b,value.a};
}
