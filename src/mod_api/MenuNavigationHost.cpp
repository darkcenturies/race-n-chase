#include "common.h"
#include "MenuNavigationHost.h"
#include "MenuNavigationService.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuHost.h"
#include "MenuFlowHost.h"
#include "Frontend.h"
#include "Pad.h"
#include "Timer.h"
#include "Font.h"
#include "PlayerSkin.h"
#include "DMAudio.h"
#include "main.h"
#include <array>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
extern int GetOptionCount(int);
extern bool Gta2kMenuMusicOwnsStream();
namespace {
const Re3MenuNavigationService* Service(){const auto* h=Re3GetModApi(1);if(!h || !h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(menu) || !c->menu || c->menu->size<sizeof(Re3MenuService) || c->menu->version!=1)return nullptr;const auto* n=c->menu->navigation;return n && n->size>=sizeof(*n) && n->version==1?n:nullptr;}
uint32_t Semantic(int page){switch(page){case MENUPAGE_START_MENU:case MENUPAGE_PAUSE_MENU:case MENUPAGE_NEW_GAME:return RE3_NAV_PLAY;case MENUPAGE_STATS:return RE3_NAV_STATS;case MENUPAGE_BRIEFS:return RE3_NAV_BRIEFS;case MENUPAGE_CONTROLLER_PC:return RE3_NAV_CONTROLS;case MENUPAGE_SOUND_SETTINGS:return RE3_NAV_AUDIO;case MENUPAGE_DISPLAY_SETTINGS:return RE3_NAV_DISPLAY;case MENUPAGE_GRAPHICS_SETTINGS:return RE3_NAV_GRAPHICS;case MENUPAGE_LANGUAGE_SETTINGS:return RE3_NAV_LANGUAGE;case MENUPAGE_MAP:return RE3_NAV_MAP;case MENUPAGE_SKIN_SELECT:return RE3_NAV_PLAYER;case MENUPAGE_MULTIPLAYER_MAIN:return RE3_NAV_GALLERY;case MENUPAGE_EXIT:return RE3_NAV_QUIT;default:if(page>=MENUPAGE_MOD_SETTINGS_0 && page<=MENUPAGE_MOD_SETTINGS_7)return RE3_NAV_GRAPHICS;return RE3_NAV_NONE;}}
int Native(uint32_t page,bool loaded){switch(page){case RE3_NAV_PLAY:return loaded?MENUPAGE_NEW_GAME:MENUPAGE_START_MENU;case RE3_NAV_STATS:return MENUPAGE_STATS;case RE3_NAV_BRIEFS:return MENUPAGE_BRIEFS;case RE3_NAV_CONTROLS:return MENUPAGE_CONTROLLER_PC;case RE3_NAV_AUDIO:return MENUPAGE_SOUND_SETTINGS;case RE3_NAV_DISPLAY:return MENUPAGE_DISPLAY_SETTINGS;case RE3_NAV_GRAPHICS:return MENUPAGE_GRAPHICS_SETTINGS;case RE3_NAV_LANGUAGE:return MENUPAGE_LANGUAGE_SETTINGS;case RE3_NAV_MAP:return MENUPAGE_MAP;case RE3_NAV_PLAYER:return MENUPAGE_SKIN_SELECT;case RE3_NAV_GALLERY:return MENUPAGE_MULTIPLAYER_MAIN;case RE3_NAV_QUIT:return MENUPAGE_EXIT;default:return -1;}}
Re3MenuNavigationFrame Frame(CMenuManager& m,const Re3MenuFrame& frame){uint32_t parent=0;int page=m.m_nCurrScreen;for(int i=0;i<MENUPAGES && page>=0 && page<MENUPAGES;++i){const int next=aScreens[page].m_PreviousPage[m.m_bGameNotLoaded?0:1];if(next==page)break;if((parent=Semantic(next))!=0)break;page=next;}
 return {sizeof(Re3MenuNavigationFrame),Semantic(m.m_nCurrScreen),parent,m.m_bGameNotLoaded?0u:1u,m.m_bRenderGameInMenu?1u:0u,m.m_bShowMouse?1u:0u,0,frame};}
struct DrawScope {
 static constexpr int states[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::ALPHATESTFUNC,rw::ALPHATESTREF,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND};std::array<rw::uint32,std::size(states)> saved{};RwRaster* raster=nullptr;decltype(CFont::Details) font=CFont::Details;
 DrawScope(){CFont::DrawFonts();for(size_t i=0;i<saved.size();++i)saved[i]=rw::GetRenderState(states[i]);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::ALPHATESTREF,0);rw::SetRenderState(rw::ZTESTENABLE,FALSE);rw::SetRenderState(rw::ZWRITEENABLE,FALSE);rw::SetRenderState(rw::VERTEXALPHA,TRUE);rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);}
 ~DrawScope(){CFont::DrawFonts();CFont::Details=font;for(size_t i=0;i<saved.size();++i)rw::SetRenderState(states[i],saved[i]);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);}
};
}
bool Re3MenuNavigationInput(CMenuManager& m){const auto* s=Service();if(!s || !s->input)return false;const Re3MenuFrame menu{sizeof(menu),m.GetIsMenuActive()?1u:0u,Re3CampaignMenuKind(m),CTimer::GetTimeInMillisecondsPauseMode(),m.m_PrefsLanguage==CMenuManager::LANGUAGE_AMERICAN?1u:0u,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),float(m.m_nMousePosX),float(m.m_nMousePosY),float(m.m_nMouseOldPosX),float(m.m_nMouseOldPosY)};auto f=Frame(m,menu);auto* p=CPad::GetPad(0);if(p->GetLeftMouseJustDown())f.buttons|=RE3_NAV_CLICK;const bool ctrlTab=(p->GetLeftCtrl() || p->GetRightCtrl()) && p->GetTabJustDown();if(p->GetLeftShoulder1JustDown() || ctrlTab && p->GetShift())f.buttons|=RE3_NAV_PREVIOUS;if(p->GetRightShoulder1JustDown() || ctrlTab && !p->GetShift())f.buttons|=RE3_NAV_NEXT;Re3MenuNavigationCommand out{sizeof(out)};if(!s->input(s->user,&f,&out) || !out.consumed)return false;const int target=Native(out.target,!m.m_bGameNotLoaded);if(target<0 || target>=MENUPAGES)return false;
 if(target!=m.m_nCurrScreen){m.ThingsToDoBeforeGoingBack();m.ResetHelperText();if(target==MENUPAGE_SKIN_SELECT)CPlayerSkin::BeginFrontendSkinEdit();m.m_nPrevScreen=m.m_nCurrScreen;m.m_nCurrScreen=target;m.m_nCurrOption=0;m.m_nSelectedListRow=m.m_nFirstVisibleRowOnList=0;m.m_nScrollbarTopMargin=0;if(target!=MENUPAGE_SKIN_SELECT)m.m_nTotalListRow=GetOptionCount(target);else{m.m_nCurrExLayer=HOVEROPTION_LIST;m.m_bSkinsEnumerated=false;}m.m_nScreenChangeDelayTimer=CTimer::GetTimeInMillisecondsPauseMode();m.m_nMenuFadeAlpha=0;if(target==MENUPAGE_SOUND_SETTINGS && !Gta2kMenuMusicOwnsStream())DMAudio.PlayFrontEndTrack(m.m_PrefsRadioStation,TRUE);DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_NAVIGATION,0);}
 m.m_bShowMouse=out.show_mouse!=0;m.m_nHoverOption=HOVEROPTION_NOT_HOVERING;return true;
}
void Re3MenuNavigationDraw(CMenuManager& m,const Re3MenuFrame& menu){const auto* s=Service();if(s && s->draw){const auto f=Frame(m,menu);DrawScope scope;s->draw(s->user,Re3MenuCanvas(),&f);}}
