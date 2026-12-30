#include "common.h"
#include "PlayerSetupHost.h"
#include "PlayerSetupService.h"
#include "MenuPresentationHost.h"
#include "MenuHost.h"
#include "AppearanceHost.h"
#include "collection-appearance/source/SkinPresentation.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Frontend.h"
#include "PlayerSkin.h"
#include "Lists.h"
#include "PlayerInfo.h"
#include "World.h"
#include "Timer.h"
#include "Pad.h"
#include "Font.h"
#include "Text.h"
#include "DMAudio.h"
#include "AudioManager.h"
#include "main.h"
#include <array>
#include <vector>
#include <algorithm>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
bool refreshPreview=true;
const Re3PlayerSetupService* Service(){const auto* h=Re3GetModApi(1);if(!h || !h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(player_setup) || !c->player_setup)return nullptr;const auto* s=c->player_setup;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
struct Snapshot {
 std::vector<tSkinInfo*> native;std::vector<std::array<wchar,128>> labels;std::vector<Re3PlayerSetupRow> rows;Re3PlayerSetupFrame frame{};
 bool Read(CMenuManager& menu){Re3MenuLayout layout{};if(menu.m_nCurrScreen!=MENUPAGE_SKIN_SELECT || !Re3CampaignMenuLayout(layout))return false;
  for(auto* skin=menu.m_pSkinListHead.nextSkin;skin;skin=skin->nextSkin){if(native.size()>=4096)return false;native.push_back(skin);}labels.resize(native.size());rows.resize(native.size());
  for(unsigned i=0;i<native.size();++i){auto* skin=native[i];AsciiToUnicode(skin->skinNameDisplayed,labels[i].data());Re3AppearanceChoice choice{};const bool described=Re3AppearanceDescribe(skin->skinNameOriginal,choice);rows[i]={skin->skinNameOriginal,reinterpret_cast<const uint16_t*>(labels[i].data()),Re3AppearanceSelectable(skin->skinNameOriginal)?1u:0u,described?Re3MenuColour{choice.r,choice.g,choice.b,choice.a}:Re3MenuColour{255,255,255,255}};}
  frame={sizeof(frame),{sizeof(Re3MenuFrame),menu.GetIsMenuActive()?1u:0u,RE3_MENU_OTHER,CTimer::GetTimeInMillisecondsPauseMode(),menu.m_PrefsLanguage==CMenuManager::LANGUAGE_AMERICAN?1u:0u,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),float(menu.m_nMousePosX),float(menu.m_nMousePosY),float(menu.m_nMouseOldPosX),float(menu.m_nMouseOldPosY),menu.m_nCurrOption,0,nullptr,nullptr,RE3_MENU_TABLE|RE3_MENU_PLAYER_SETUP},layout.origin_x,layout.position_scale_x*640,menu.m_nSelectedListRow,menu.m_nFirstVisibleRowOnList,uint32_t(rows.size()),rows.data(),menu.m_PrefsSkinFile,menu.m_bShowMouse?1u:0u,menu.m_nHoverOption==HOVEROPTION_CLICKED_SCROLL_UP?1u:0u,menu.m_nHoverOption==HOVEROPTION_CLICKED_SCROLL_DOWN?1u:0u,uint32_t(menu.FadeIn(255))};return true;
 }
};
bool Normalize(CMenuManager& menu,Snapshot& snapshot,int previous){const auto* s=Service();if(!s || !s->normalize)return false;Re3PlayerSetupSelection selection{sizeof(selection)};if(!s->normalize(s->user,snapshot.rows.data(),uint32_t(snapshot.rows.size()),menu.m_nSelectedListRow,menu.m_nFirstVisibleRowOnList,menu.m_nSelectedListRow<previous?-1:1,&selection))return false;
 menu.m_nSelectedListRow=(std::max)(0,selection.selected);menu.m_nFirstVisibleRowOnList=(std::max)(0,selection.first);menu.m_nScrollbarTopMargin=selection.scroll_margin;menu.m_nTotalListRow=int(snapshot.rows.size());snapshot.frame.selected=selection.selected;snapshot.frame.first=selection.first;
 if(selection.selected<0 || unsigned(selection.selected)>=snapshot.native.size())return false;menu.m_pSelectedSkin=snapshot.native[selection.selected];const auto* key=menu.m_pSelectedSkin->skinNameOriginal;if(refreshPreview || strcmp(menu.m_aSkinName,key)){const bool entering=refreshPreview;refreshPreview=false;strncpy(menu.m_aSkinName,key,sizeof(menu.m_aSkinName)-1);menu.m_aSkinName[sizeof(menu.m_aSkinName)-1]=0;CWorld::Players[0].SetPlayerSkin(menu.m_aSkinName);if(entering)Re3AppearanceRefreshPreview();}return true;
}
struct DrawScope {
 RwUInt32 test=0,write=0,alpha=0,src=0,dst=0,filter=0,address=0;RwRaster* raster=nullptr;decltype(CFont::Details) font=CFont::Details;
 DrawScope(){CFont::DrawFonts();RwRenderStateGet(rwRENDERSTATEZTESTENABLE,&test);RwRenderStateGet(rwRENDERSTATEZWRITEENABLE,&write);RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE,&alpha);RwRenderStateGet(rwRENDERSTATESRCBLEND,&src);RwRenderStateGet(rwRENDERSTATEDESTBLEND,&dst);RwRenderStateGet(rwRENDERSTATETEXTUREFILTER,&filter);RwRenderStateGet(rwRENDERSTATETEXTUREADDRESS,&address);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)FALSE);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)rwBLENDSRCALPHA);RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)rwBLENDINVSRCALPHA);}
 ~DrawScope(){CFont::DrawFonts();CFont::Details=font;RwRenderStateSet(rwRENDERSTATEZTESTENABLE,(void*)uintptr_t(test));RwRenderStateSet(rwRENDERSTATEZWRITEENABLE,(void*)uintptr_t(write));RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)uintptr_t(alpha));RwRenderStateSet(rwRENDERSTATESRCBLEND,(void*)uintptr_t(src));RwRenderStateSet(rwRENDERSTATEDESTBLEND,(void*)uintptr_t(dst));RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)uintptr_t(filter));RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,(void*)uintptr_t(address));RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);}
};
}
bool Re3PlayerSetupActive(){return FrontEndMenuManager.m_nCurrScreen==MENUPAGE_SKIN_SELECT && Service() && Re3CampaignMenuLayoutActive();}
bool Re3PlayerSetupShowFileDate(const char* key){
    // Stock skins such as playa2 are ordinary BMPs alongside imported skins.
    return gta2k_skin::SkinLabel(key)==nullptr;
}
int Re3PlayerSetupRows(){const auto* s=Service();if(!s || !s->layout || !Re3PlayerSetupActive())return 30;Re3PlayerSetupLayout value{sizeof(value)};s->layout(s->user,&value);return int(std::clamp(value.rows,1u,30u));}
float Re3PlayerSetupScrollHeight(){const auto* s=Service();if(!s || !s->layout || !Re3PlayerSetupActive())return 263;Re3PlayerSetupLayout value{sizeof(value)};s->layout(s->user,&value);return value.scroll_height;}
bool Re3PlayerSetupBeforeInput(CMenuManager& menu,bool& goBack) try {
 const auto* s=Service();Snapshot snapshot;if(!s || !s->hit || !snapshot.Read(menu))return false;menu.m_nCurrExLayer=HOVEROPTION_LIST;menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;
 if(menu.m_nMenuFadeAlpha>=255 && s->zoom_input){auto* pad=CPad::GetPad(0);const Re3PlayerSetupZoomInput input{sizeof(input),pad->GetMouseWheelUpJustDown()?1u:0u,pad->GetMouseWheelDownJustDown()?1u:0u,(pad->GetMouseWheelUp() || pad->GetMouseWheelDown())?1u:0u,pad->GetPageUpJustDown()?1u:0u,pad->GetPageDownJustDown()?1u:0u,pad->GetRightShoulder2()?1u:0u,pad->GetLeftShoulder2()?1u:0u};if(s->zoom_input(s->user,&snapshot.frame,&input))return true;}
 const bool click=CPad::GetPad(0)->GetLeftMouseJustDown();if(!menu.m_bShowMouse && !click)return false;if(click)menu.m_bShowMouse=true;Re3PlayerSetupHit hit{sizeof(hit)};if(!s->hit(s->user,&snapshot.frame,&hit))return false;
 switch(hit.control){case RE3_SETUP_BACK:menu.m_nHoverOption=HOVEROPTION_BACK;if(click){goBack=true;return true;}break;
 case RE3_SETUP_ROW:menu.m_nHoverOption=HOVEROPTION_LIST;if(click){const int previous=menu.m_nSelectedListRow;if(hit.row>=0 && unsigned(hit.row)<snapshot.rows.size() && snapshot.rows[hit.row].selectable){menu.m_nSelectedListRow=hit.row;if(Normalize(menu,snapshot,previous)){if(previous==hit.row){strncpy(menu.m_PrefsSkinFile,menu.m_aSkinName,sizeof(menu.m_PrefsSkinFile)-1);menu.m_PrefsSkinFile[sizeof(menu.m_PrefsSkinFile)-1]=0;CWorld::Players[0].SetPlayerSkin(menu.m_PrefsSkinFile);menu.SaveSettings();DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_SETTING_CHANGE,0);}else DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_NAVIGATION,0);}}menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;return true;}break;
 case RE3_SETUP_UP:menu.m_nHoverOption=HOVEROPTION_OVER_SCROLL_UP;break;case RE3_SETUP_DOWN:menu.m_nHoverOption=HOVEROPTION_OVER_SCROLL_DOWN;break;case RE3_SETUP_PAGE_UP:menu.m_nHoverOption=HOVEROPTION_PAGEUP;break;case RE3_SETUP_PAGE_DOWN:menu.m_nHoverOption=HOVEROPTION_PAGEDOWN;break;default:break;}return false;
}catch(...){return false;}
void Re3PlayerSetupAfterInput(CMenuManager& menu,int previous) try {Snapshot snapshot;if(Service() && snapshot.Read(menu))Normalize(menu,snapshot,previous);}catch(...){}
void Re3PlayerSetupEnter(){refreshPreview=true;}
bool Re3PlayerSetupDraw(CMenuManager& menu) try {const auto* s=Service();Snapshot snapshot;if(!s || !s->draw || !snapshot.Read(menu))return false;Normalize(menu,snapshot,menu.m_nSelectedListRow);{DrawScope scope;if(!s->draw(s->user,Re3MenuCanvas(),&snapshot.frame))return false;}if(!snapshot.rows.empty())CPlayerSkin::RenderFrontendSkinEdit();return true;}catch(...){return false;}

float Re3PlayerSetupZoom(){const auto* s=Service();return s && s->zoom?s->zoom(s->user):1;}
bool Re3PlayerSetupPreviewRect(float& left,float& top,float& right,float& bottom){
 const auto* s=Service();Re3MenuLayout view{sizeof(view)};
 if(!s || !s->layout || !Re3CampaignMenuLayout(view))return false;
 Re3PlayerSetupLayout layout{sizeof(layout)};s->layout(s->user,&layout);
 left=view.origin_x+layout.preview_left*view.position_scale_x;top=layout.preview_top*view.scale_y;
 right=view.origin_x+layout.preview_right*view.position_scale_x;bottom=layout.preview_bottom*view.scale_y;return true;
}
