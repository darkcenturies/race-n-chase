#include "common.h"
#include "GalleryHost.h"
#include "GalleryService.h"
#include "MenuPresentationHost.h"
#include "MenuHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Frontend.h"
#include "frontendoption.h"
#include "Font.h"
#include "Timer.h"
#include "Pad.h"
#include "main.h"
#include <array>
#include <cstring>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3GalleryService* Service(){const auto* h=Re3GetModApi(1);if(!h || !h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(gallery) || !c->gallery)return nullptr;const auto* s=c->gallery;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
bool Frame(CMenuManager& menu,Re3GalleryFrame& f){if(menu.m_nCurrScreen!=MENUPAGE_MULTIPLAYER_MAIN)return false;Re3MenuLayout layout{sizeof(layout)};if(!Re3CampaignMenuLayout(layout))return false;f={};f.size=sizeof(f);f.menu={sizeof(Re3MenuFrame),menu.GetIsMenuActive()?1u:0u,RE3_MENU_OTHER,CTimer::GetTimeInMillisecondsPauseMode(),menu.m_PrefsLanguage==CMenuManager::LANGUAGE_AMERICAN?1u:0u,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),float(menu.m_nMousePosX),float(menu.m_nMousePosY),float(menu.m_nMouseOldPosX),float(menu.m_nMouseOldPosY),menu.m_nCurrOption,0,nullptr,nullptr,RE3_MENU_TABLE};f.origin_x=layout.origin_x;f.content_width=layout.position_scale_x*640;f.input_enabled=menu.m_nMenuFadeAlpha>=255;f.show_mouse=menu.m_bShowMouse;f.alpha=menu.FadeIn(255);return true;}
struct DrawScope {
 static constexpr int states[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::ALPHATESTFUNC,rw::ALPHATESTREF,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND};std::array<rw::uint32,sizeof(states)/sizeof(states[0])> saved{};RwRaster* raster=nullptr;decltype(CFont::Details) font=CFont::Details;
 DrawScope(){CFont::DrawFonts();for(size_t i=0;i<saved.size();++i)saved[i]=rw::GetRenderState(states[i]);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::ALPHATESTREF,0);rw::SetRenderState(rw::ZTESTENABLE,FALSE);rw::SetRenderState(rw::ZWRITEENABLE,FALSE);rw::SetRenderState(rw::VERTEXALPHA,TRUE);rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);}
 ~DrawScope(){CFont::DrawFonts();CFont::Details=font;for(size_t i=0;i<saved.size();++i)rw::SetRenderState(states[i],saved[i]);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);}
};
}
void Re3GalleryPrepare(){const auto* s=Service();if(!s || !s->title_key)return;const char* title=s->title_key(s->user);if(!title || strlen(title)>7)return;auto& page=aScreens[MENUPAGE_MULTIPLAYER_MAIN];strncpy(page.m_ScreenName,title,sizeof(page.m_ScreenName));page.m_ScreenName[sizeof(page.m_ScreenName)-1]=0;page.m_PreviousPage[0]=page.m_PreviousPage[1]=MENUPAGE_OPTIONS;for(auto& entry:page.m_aEntries)entry={};
 // This native action binds the provided page title to the existing menu slot.
 bool present=false;for(const auto& entry:aScreens[MENUPAGE_OPTIONS].m_aEntries)if(entry.m_Action==MENUACTION_CHANGEMENU && entry.m_TargetMenu==MENUPAGE_MULTIPLAYER_MAIN)present=true;
 if(!present){FrontendOptionSetCursor(MENUPAGE_OPTIONS,-2,false);FrontendOptionAddBuiltinAction(title,MENUACTION_CHANGEMENU,MENUPAGE_MULTIPLAYER_MAIN,SAVESLOT_NONE);}
}
bool Re3GalleryInput(CMenuManager& menu){const auto* s=Service();Re3GalleryFrame f{};if(!s || !Frame(menu,f))return false;auto* p=CPad::GetPad(0);if(p->GetEscapeJustDown() || p->GetTriangleJustDown())f.buttons|=RE3_GALLERY_BACK;if(p->GetCrossJustDown() || p->GetEnterJustDown())f.buttons|=RE3_GALLERY_SELECT;if(p->GetCharJustDown('R'))f.buttons|=RE3_GALLERY_REFRESH;if(p->GetLeftJustDown() || p->GetDPadLeftJustDown() || p->GetMouseWheelUpJustDown())f.buttons|=RE3_GALLERY_LEFT;if(p->GetRightJustDown() || p->GetDPadRightJustDown() || p->GetMouseWheelDownJustDown())f.buttons|=RE3_GALLERY_RIGHT;if(p->GetUpJustDown() || p->GetDPadUpJustDown())f.buttons|=RE3_GALLERY_UP;if(p->GetDownJustDown() || p->GetDPadDownJustDown())f.buttons|=RE3_GALLERY_DOWN;if(p->GetLeftMouseJustDown())f.buttons|=RE3_GALLERY_CLICK;return s->input(s->user,&f)!=0;}
bool Re3GalleryDraw(CMenuManager& menu){const auto* s=Service();Re3GalleryFrame f{};if(!s || !Frame(menu,f))return false;DrawScope scope;menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;return s->draw(s->user,Re3MenuCanvas(),&f)!=0;}
