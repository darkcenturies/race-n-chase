#include "common.h"
#include "MapHost.h"
#include "MapService.h"
#include "MenuPresentationHost.h"
#include "MenuHost.h"
#include "HudHost.h"
#include "UiClipHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "Frontend.h"
#include "Radar.h"
#include "Font.h"
#include "Zones.h"
#include "Lists.h"
#include "PlayerInfo.h"
#include "Pickups.h"
#include "ModelIndices.h"
#include "World.h"
#include "Stats.h"
#include "Timer.h"
#include "Pad.h"
#include "DMAudio.h"
#include "AudioManager.h"
#include "main.h"
#include <array>
#include <cmath>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
const Re3MapService* Service(){const auto* h=Re3GetModApi(1);if(!h || !h->service)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(map_ui) || !c->map_ui)return nullptr;const auto* s=c->map_ui;return s->size>=sizeof(*s) && s->version==1?s:nullptr;}
uint32_t Icon(void*,uint32_t id,const Re3MenuQuad* q){if(id==0 || id>=RADAR_SPRITE_COUNT || !q)return 0;auto* sprite=CRadar::RadarSprites[id];if(!sprite || !sprite->m_pTexture)return 0;const CRect box(q->left,q->top,q->right,q->bottom);if(id==RADAR_SPRITE_WAYPOINT)Gta2kDrawObjectiveWaypoint(*sprite,box,q->colour.a);else sprite->Draw(box,CRGBA(q->colour.r,q->colour.g,q->colour.b,q->colour.a));return 1;}
struct DrawScope {
 static constexpr int states[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::ALPHATESTFUNC,rw::ALPHATESTREF,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND,rw::CULLMODE};
 std::array<rw::uint32,sizeof(states)/sizeof(states[0])> saved{};RwRaster* raster=nullptr;decltype(CFont::Details) font=CFont::Details;bool map=CMenuManager::bMenuMapActive;
 DrawScope(){CFont::DrawFonts();for(size_t i=0;i<saved.size();++i)saved[i]=rw::GetRenderState(states[i]);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::ALPHATESTREF,0);rw::SetRenderState(rw::ZTESTENABLE,FALSE);rw::SetRenderState(rw::ZWRITEENABLE,FALSE);rw::SetRenderState(rw::VERTEXALPHA,TRUE);rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);}
 ~DrawScope(){CFont::DrawFonts();CFont::Details=font;CMenuManager::bMenuMapActive=map;for(size_t i=0;i<saved.size();++i)rw::SetRenderState(states[i],saved[i]);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);}
};
}
bool Re3CampaignDrawMap(CMenuManager& menu)try{
 const auto* s=Service();Re3MenuLayout layout{sizeof(layout)};if(!s || !Re3CampaignMenuLayout(layout))return false;
 const auto player=FindPlayerCoors();const auto& info=CWorld::Players[CWorld::PlayerInFocus];std::array<Re3MapPickup,NUMPICKUPS> pickups{};unsigned count=0;
 for(const auto& pickup:CPickups::aPickUps){if(pickup.m_eType==PICKUP_NONE || pickup.m_bRemoved)continue;const bool package=pickup.m_eType==PICKUP_COLLECTABLE1,rampage=pickup.m_eModelIndex==MI_PICKUP_KILLFRENZY;if(package || rampage)pickups[count++]={pickup.m_vecPos.x,pickup.m_vecPos.y,package?1u:0u,rampage?1u:0u};}
 Re3MapFrame f{};f.size=sizeof(f);f.menu={sizeof(Re3MenuFrame),menu.GetIsMenuActive()?1u:0u,RE3_MENU_OTHER,CTimer::GetTimeInMillisecondsPauseMode(),menu.m_PrefsLanguage==CMenuManager::LANGUAGE_AMERICAN?1u:0u,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),float(menu.m_nMousePosX),float(menu.m_nMousePosY),float(menu.m_nMouseOldPosX),float(menu.m_nMouseOldPosY),menu.m_nCurrOption,0,nullptr,nullptr,RE3_MENU_MAP};f.origin_x=layout.origin_x;f.content_width=layout.position_scale_x*640;f.centre_x=CMenuManager::fMapCenterX;f.centre_y=CMenuManager::fMapCenterY;f.half_size=CMenuManager::fMapSize;f.player_x=player.x;f.player_y=player.y;f.input_enabled=menu.m_nMenuFadeAlpha>=255;f.show_mouse=menu.m_bShowMouse;f.alpha=menu.FadeIn(255);f.packages=info.m_nCollectedPackages;f.total_packages=info.m_nTotalPackages;f.jumps=CStats::NumberOfUniqueJumpsFound;f.total_jumps=CStats::TotalNumberOfUniqueJumps;f.pickup_count=count;f.pickups=pickups.data();
 auto* pad=CPad::GetPad(0);const Re3MapInput input{sizeof(input),uint32_t(pad->GetCharJustDown('L') || pad->GetRightShockJustDown()),uint32_t(pad->GetRightMouseJustDown() || pad->GetCrossJustDown()),uint32_t(pad->GetLeftMouse()),uint32_t(pad->GetLeft() || pad->GetDPadLeft()),uint32_t(pad->GetRight() || pad->GetDPadRight()),uint32_t(pad->GetUp() || pad->GetDPadUp()),uint32_t(pad->GetDown() || pad->GetDPadDown()),uint32_t(pad->GetMouseWheelUp()),uint32_t(pad->GetMouseWheelDown()),uint32_t(pad->GetPageUp() || pad->GetLeftShoulder2()),uint32_t(pad->GetPageDown() || pad->GetRightShoulder2()),pad->GetLeftStickX()/128.f,pad->GetLeftStickY()/128.f};Re3MapView view{sizeof(view)};if(!s->update(s->user,&f,&input,&view))return false;
 CMenuManager::fMapCenterX=view.centre_x;CMenuManager::fMapCenterY=view.centre_y;CMenuManager::fMapSize=view.half_size;if(view.waypoint){CRadar::ToggleTargetMarker(view.world_x,view.world_y);DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_SETTING_CHANGE,0);}
 DrawScope scope;const Re3MapHost host{sizeof(host),1,nullptr,Re3MenuCanvas(),Icon};{
  Re3UiClip clip(view.left,view.top,view.right,view.bottom);if(!clip.Ready())return true;
  CMenuManager::bMenuMapActive=true;CRadar::InitFrontEndMap();Gta2kDrawRadarMenuMap(view.centre_x,view.centre_y,view.half_size,CRect(view.left,view.top,view.right,view.bottom),uint8(f.alpha));CRadar::DrawBlips();s->annotations(s->user,&host,&f,&view);
 }
 CMenuManager::bMenuMapActive=false;CVector world(view.world_x,view.world_y,0);auto* zone=CTheZones::FindSmallestZonePositionType(&world,ZONE_NAVIG);if(!zone)zone=CTheZones::FindSmallestZonePositionType(&world,ZONE_DEFAULT);s->chrome(s->user,&host,&f,&view,zone?reinterpret_cast<const uint16_t*>(zone->GetTranslatedName()):nullptr);menu.m_nHoverOption=HOVEROPTION_NOT_HOVERING;menu.m_nCurrOption=menu.m_nOptionMouseHovering=0;return true;
}catch(...){return true;}
void Re3MapRecordIcon(unsigned id,float x,float y){const auto* s=Service();if(s && CMenuManager::bMenuMapActive)s->record_icon(s->user,id,x,y);}
void Re3MapRecordObjective(float x,float y,unsigned char r,unsigned char g,unsigned char b){const auto* s=Service();if(s && CMenuManager::bMenuMapActive)s->record_objective(s->user,x,y,(unsigned(r)<<24)|(unsigned(g)<<16)|(unsigned(b)<<8)|255);}
int Re3MapSetting(unsigned id){const auto* s=Service();return s?s->setting(s->user,id):-1;}
bool Re3MapSetSetting(unsigned id,int value){const auto* s=Service();return s && s->set_setting(s->user,id,value)!=0;}
