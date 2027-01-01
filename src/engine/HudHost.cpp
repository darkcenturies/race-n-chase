#include "DialogueHost.h"
#include "AlphaWeaponHost.h"
#include "common.h"
#include "CollectionFeatures.h"
#include "HudHost.h"
#include "HudPanel.h"
#include "HudService.h"
#include "BetaNavigation.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuHost.h"
#include "Hud.h"
#include "Font.h"
#include "Radar.h"
#include "Sprite2d.h"
#include "TxdStore.h"
#include "Streaming.h"
#include "PlayerPed.h"
#include "World.h"
#include "Vehicle.h"
#include "Wanted.h"
#include "CopPed.h"
#include "Heli.h"
#include "Pools.h"
#include "Clock.h"
#include "Timer.h"
#include "Darkel.h"
#include "DarkelWeaponHost.h"
#include "Frontend.h"
#include "RwHelper.h"
#include "SpecialFX.h"
#include "Object.h"
#include "Camera.h"
#include "Script.h"
#include "CutsceneMgr.h"
#include "SmaaHost.h"
#include "Replay.h"
#include "PhotoMode.h"
#include "main.h"
#include "Pad.h"
#include <chrono>
#include <algorithm>
#include <array>
#include <vector>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
uint64_t Re3MenuCopyRasterImage(RwRaster*,Re3MenuImage*);
extern int32 gRadarTxdIds[64];
namespace {
const Re3HudService* Service(){
 if (!CollectionFeatures::GtaHud()) return nullptr;
const auto* api=Re3GetModApi(1);if(!api)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(hud) || !c->hud)return nullptr;return c->hud->size>=sizeof(Re3HudService) && c->hud->version==1?c->hud:nullptr;}
Re3HudFrame Frame(){
 Re3HudFrame f{};f.size=sizeof(f);f.time_ms=CTimer::GetTimeInMilliseconds();f.paused=CTimer::GetIsPaused();f.width=float(SCREEN_WIDTH);f.height=float(SCREEN_HEIGHT);
 auto* p=FindPlayerPed();f.player_present=p!=nullptr;if(!p)return f;const auto& info=CWorld::Players[CWorld::PlayerInFocus];const auto* w=p->GetWeapon();const auto pos=p->GetPosition();f.x=pos.x;f.y=pos.y;f.z=pos.z;f.health=p->m_fHealth;f.armour=p->m_fArmour;f.money=info.m_nVisibleMoney;f.hour=CClock::GetHours();f.minute=CClock::GetMinutes();f.weapon=int32_t(w->m_eWeaponType);f.ammo=int32_t(w->m_nAmmoTotal);f.frenzy=CDarkel::FrenzyOnGoing();f.health_flash=CHud::m_ItemToFlash==ITEM_HEALTH;f.armour_flash=CHud::m_ItemToFlash==ITEM_ARMOUR;f.jail_free=info.m_bGetOutOfJailFree;f.hospital_free=info.m_bGetOutOfHospitalFree;
 if(p->m_pWanted){f.wanted=p->m_pWanted->GetWantedLevel();f.wanted_changed_ms=p->m_pWanted->m_nLastWantedLevelChange;f.ignored=p->m_pWanted->IsIgnored();}
 f.weapon_variant=Re3DarkelSelectedWeapon();if(f.weapon_variant){f.weapon_icon_file=Re3DarkelWeaponIconFile();f.weapon_icon_name=Re3DarkelWeaponIconName();f.ammo=Re3DarkelWeaponAmmo(f.weapon_variant);}
 else if(const auto* icon=Re3AlphaWeaponIconName(f.weapon)){
    f.weapon_variant=uint32_t(f.weapon);
    f.weapon_icon_file=Re3AlphaWeaponIconFile();
    f.weapon_icon_name=icon;
    if(f.weapon == WEAPONTYPE_GOLFCLUB || f.weapon == WEAPONTYPE_CROWBAR)f.ammo=-1;
 }

 auto* vehicle=FindPlayerVehicle();f.location_banner=!vehicle && CHud::m_pZoneName && (CHud::m_ZoneState || CHud::m_pZoneName!=CHud::m_pLastZoneName) && !CHud::m_Message[0] && !CHud::m_BigMessage[2][0];f.vehicle_banner=vehicle && vehicle->pDriver==p && CHud::m_pVehicleName && !CHud::m_BigMessage[2][0] && p->IsPedDoingDriveByShooting();f.in_vehicle=vehicle!=nullptr;return f;
}
bool Style(Re3HudStyle& out){const auto* s=Service();if(!s)return false;const auto f=Frame();return s->style(s->user,&f,&out)!=0;}
struct StateScope {
 static constexpr int states[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::ALPHATESTFUNC,rw::ALPHATESTREF,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND};
 std::array<rw::uint32,sizeof(states)/sizeof(states[0])> saved{};RwRaster* raster=nullptr;RwUInt32 cull=0;
 StateScope(){for(size_t i=0;i<saved.size();++i)saved[i]=rw::GetRenderState(states[i]);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);RwRenderStateGet(rwRENDERSTATECULLMODE,&cull);}
 void Overlay(){rw::SetRenderState(rw::ALPHATESTFUNC,rw::ALPHAALWAYS);rw::SetRenderState(rw::ALPHATESTREF,0);rw::SetRenderState(rw::ZTESTENABLE,FALSE);rw::SetRenderState(rw::ZWRITEENABLE,FALSE);rw::SetRenderState(rw::VERTEXALPHA,TRUE);rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);}
 ~StateScope(){for(size_t i=0;i<saved.size();++i)rw::SetRenderState(states[i],saved[i]);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)uintptr_t(cull));}
};
uint64_t Builtin(void*,uint32_t role,int32_t index,Re3MenuImage* info){
 RwTexture* texture=nullptr;if(role==RE3_HUD_FONT){for (const char* bank : {"hud", "fonts"}) {
    const int slot = CTxdStore::FindTxdSlot(bank);
    if (slot < 0) continue;
    auto* dictionary = CTxdStore::GetSlot(slot)->texDict;
    if (dictionary) texture = RwTexDictionaryFindNamedTexture(dictionary, "font3");
    if (texture) break;
}}
 else if(role==RE3_HUD_WEAPON){const int base=Re3AlphaWeaponIconBase(index);if(base>=WEAPONTYPE_UNARMED && base<=WEAPONTYPE_DETONATOR)texture=CHud::Sprites[base].m_pTexture;}
 return texture?Re3MenuCopyRasterImage(texture->raster,info):0;
}
void Triangles(void*,const Re3HudVertex* source,uint32_t count)noexcept{try{
 if(!source || !count || count>262144 || count%3)return;std::vector<RwIm2DVertex> vertices(count);for(uint32_t i=0;i<count;++i){const auto& v=source[i];CRadar::Setup2dVertex(vertices[i],v.x,v.y,CRGBA(v.colour.r,v.colour.g,v.colour.b,v.colour.a));}
 RwRenderStateSet(rwRENDERSTATETEXTURERASTER,nil);RwRenderStateSet(rwRENDERSTATESHADEMODE,(void*)rwSHADEMODEGOURAUD);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);RwIm2DRenderPrimitive(rwPRIMTYPETRILIST,vertices.data(),int(count));
}catch(...){}}
std::vector<Re3HudPursuer> pursuers;
uint32_t Pursuer(void*,uint32_t index,Re3HudPursuer* result)noexcept{try{
 if(!result)return 0;if(index==0){pursuers.clear();auto* p=FindPlayerPed();if(!p || !p->m_pWanted)return 0;const auto add=[&](CEntity* e,uint32_t kind){const auto pos=e->GetPosition();pursuers.push_back({pos.x,pos.y,pos.z,kind});};for(auto* cop:p->m_pWanted->m_pCops)if(cop && cop->m_bIsInPursuit && !cop->DyingOrDead())add(cop,0);
  if(p->m_pWanted->NumOfHelisRequired()>0)for(auto* heli:CHeli::pHelis)if(heli && heli->m_heliType==HELI_TYPE_RANDOM && heli->m_fHealth>0)add(heli,1);
  auto* pool=CPools::GetVehiclePool();if(pool)for(int i=0;i<pool->GetSize();++i){auto* vehicle=pool->GetSlot(i);if(!vehicle || vehicle==FindPlayerVehicle() || !vehicle->bIsLawEnforcer || !vehicle->pDriver || vehicle->pDriver->DyingOrDead())continue;const auto mission=vehicle->AutoPilot.m_nCarMission;if(mission>=MISSION_RAMPLAYER_FARAWAY && mission<=MISSION_BLOCKPLAYER_HANDBRAKESTOP)add(vehicle,2);}}
 if(index>=pursuers.size())return 0;*result=pursuers[index];return 1;
}catch(...){pursuers.clear();return 0;}}
uint32_t Sight(void*,float x,float y,float z,float tx,float ty,float tz){return CWorld::GetIsLineOfSightClear(CVector(x,y,z),CVector(tx,ty,tz),true,false,false,true,false,true)?1u:0u;}
Re3HudHost Host(){return {sizeof(Re3HudHost),1,nullptr,Re3MenuCanvas(),Builtin,Triangles,Pursuer,Sight};}
struct Tile{RwTexture* source=nullptr;CSprite2d overlay;uint32_t palette=UINT32_MAX;};
std::array<Tile,64> tiles;Tile waypoint;
void Clear(Tile& t){t.overlay.Delete();if(t.source)RwTextureDestroy(t.source);t.source=nullptr;t.palette=UINT32_MAX;}
RwTexture* Transform(Tile& t,RwTexture* texture,uint32_t key,uint32_t role){
 const auto* s=Service();if(!s || !texture || !texture->raster)return texture;if(t.source==texture && t.palette==key)return t.overlay.m_pTexture?t.overlay.m_pTexture:texture;Clear(t);t.source=texture;texture->addRef();t.palette=key;
 auto* image=texture->raster->toImage();if(!image)return texture;image->convertTo32();const bool converted=image->pixels && s->transform_pixels(s->user,role,image->pixels,image->width,image->height,image->stride);if(!converted){RwImageDestroy(image);return texture;}
 int32 w,h,d,f;RwImageFindRasterFormat(image,rwRASTERTYPETEXTURE,&w,&h,&d,&f);auto* raster=RwRasterCreate(w,h,d,f);const bool loaded=raster && RwRasterSetFromImage(raster,image);RwImageDestroy(image);if(!loaded){if(raster)RwRasterDestroy(raster);return texture;}t.overlay.m_pTexture=RwTextureCreate(raster);if(!t.overlay.m_pTexture){RwRasterDestroy(raster);return texture;}RwTextureSetFilterMode(t.overlay.m_pTexture,rwFILTERLINEAR);RwTextureSetAddressing(t.overlay.m_pTexture,rwTEXTUREADDRESSCLAMP);return t.overlay.m_pTexture;
}
uint32 Packed(CRGBA c){return (uint32(c.r)<<24)|(uint32(c.g)<<16)|(uint32(c.b)<<8)|c.a;}
CRGBA Unpack(uint32 c){return {uint8(c>>24),uint8(c>>16),uint8(c>>8),uint8(c)};}
bool BetaNavigation(){
    return CollectionFeatures::SessionPolicy("Navigation");
}
uint32 Colour(uint32 role,uint32 original){
    if(BetaNavigation())return BetaNavigationColour(role,original);
    const auto* s=Service();return s?s->colour(s->user,role,original):original;}
}
bool Re3HudAvailable(){return Service()!=nullptr;}
bool Gta2kAlphaHudDrawStatus(){const auto* s=Service();if(!s)return false;StateScope state;state.Overlay();const auto frame=Frame();const auto host=Host();return s->draw_status(s->user,&host,&frame)!=0;}
bool Gta2kWantedHeadsDraw(){const auto* s=Service();if(!s)return false;StateScope state;state.Overlay();const auto frame=Frame();const auto host=Host();return s->draw_wanted(s->user,&host,&frame)!=0;}
float Gta2kWantedHelpTop(float top){const auto* s=Service();if(!s)return top;const auto frame=Frame();return s->help_top(s->user,&frame,top);}
CRGBA Gta2kHelpPanelRGBA(float nativeFade){return gta2k::HelpPanel<CRGBA>(nativeFade);}
bool Gta2kAlphaRadarBounds(float& l,float& t,float& w,float& h){Re3HudStyle style{sizeof(style)};if(!Style(style) || !style.active)return false;const auto slot=CTxdStore::FindTxdSlot("fonts");auto* dict=slot>=0?CTxdStore::GetSlot(slot):nullptr;auto* font=dict && dict->texDict?RwTexDictionaryFindNamedTexture(dict->texDict,"font3"):nullptr;if(!font || !font->raster || font->raster->width!=1024 || font->raster->height!=1024)return false;l=style.radar_left;t=style.radar_top;w=style.radar_width;h=style.radar_height;return true;}
bool Gta2kAlphaRadarMask(){Re3HudStyle style{sizeof(style)};float l,t,w,h;if(!Gta2kAlphaRadarBounds(l,t,w,h) || !Style(style))return false;const auto* s=Service();std::array<float,4*66*2> xy{};if(!s || s->radar_mask(s->user,&style,xy.data(),uint32_t(xy.size()))!=4*66)return false;
 // Each native corner fan retains the radar depth-mask contract. Local storage
 // avoids the eight-vertex CSprite2d scratch buffer.
 std::array<RwIm2DVertex,66> vertices{};float seed[2]{l,t};CSprite2d::SetMaskVertices(1,seed);const auto seedVertex=CSprite2d::GetVertices()[0];for(int q=0;q<4;++q){for(int i=0;i<66;++i){vertices[i]=seedVertex;RwIm2DVertexSetScreenX(&vertices[i],xy[(q*66+i)*2]);RwIm2DVertexSetScreenY(&vertices[i],xy[(q*66+i)*2+1]);}RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN,vertices.data(),66);}return true;}
uint8 Gta2kRadarMapAlpha(){return Service()?(CMenuManager::bMenuMapActive?255:216):255;}
void Gta2kAlphaRadarBackground(){float l,t,w,h;Re3HudStyle style{sizeof(style)};if(!Gta2kAlphaRadarBounds(l,t,w,h) || !Style(style))return;const auto c=style.radar_background;RwRenderStateSet(rwRENDERSTATETEXTURERASTER,nil);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);const CRGBA colour(c.r,c.g,c.b,Gta2kRadarMapAlpha());CSprite2d::SetVertices(CRect(l,t,l+w,t+h),colour,colour,colour,colour,false);for(int i=0;i<4;++i)RwIm2DVertexSetScreenZ(&CSprite2d::GetVertices()[i],RwIm2DGetNearScreenZ()+.0001f);RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN,CSprite2d::GetVertices(),4);}
void Gta2kDrawRadarPlayerDot(float x,float y){const auto* s=Service();if(!s)return;StateScope state;const auto host=Host();s->draw_dot(s->user,&host,x,y,float(SCREEN_HEIGHT));}
#if __has_include("CollectionFeatures.h")
#include "CollectionFeatures.h"
static std::array<RwTexDictionary*,64> collectionRadarBanks{};
static std::array<bool,64> collectionRadarRead{};
static RwTexture* CollectionRadarTile(RwTexture* stock,int index){
    if(index<0 || index>=64 || !CollectionFeatures::GtaRadar())return stock;
    char tile[16];snprintf(tile,sizeof(tile),"radar%02d",index);
    if(!collectionRadarRead[index]){
        collectionRadarRead[index]=true;
        const auto file=ModData::LivePath("map-bank",std::string(tile)+".txd");
        if(!file)return stock;
        if(auto* stream=RwStreamOpen(rwSTREAMFILENAME,rwSTREAMREAD,file)){
            if(RwStreamFindChunk(stream,rwID_TEXDICTIONARY,nil,nil))collectionRadarBanks[index]=RwTexDictionaryGtaStreamRead(stream);
            RwStreamClose(stream,nil);
        }
    }
    auto* bank=collectionRadarBanks[index];
    auto* replacement=bank ? RwTexDictionaryFindNamedTexture(bank,tile) : nullptr;
    return replacement ? replacement : stock;
}
#endif
void Re3ReloadCollectionRadar(){
    for(auto& t:tiles)Clear(t);
#if __has_include("CollectionFeatures.h")
    for(auto& bank:collectionRadarBanks){if(bank)RwTexDictionaryDestroy(bank);bank=nullptr;}
    collectionRadarRead.fill(false);
#endif
}
RwRaster* Gta2kAlphaRadarRaster(RwTexture* texture,int index,bool menu){
#if __has_include("CollectionFeatures.h")
    texture=CollectionRadarTile(texture,index);
#endif
float l,t,w,h;Re3HudStyle style{sizeof(style)};if(!texture || index<0 || index>=64 || !Style(style) || (!menu && (CMenuManager::bMenuMapActive || !Gta2kAlphaRadarBounds(l,t,w,h))))return texture?texture->raster:nil;return Transform(tiles[index],texture,style.palette_key,RE3_HUD_RADAR_PIXELS)->raster;}
void Gta2kDrawRadarMenuMap(float cx,float cy,float size,const CRect& view,uint8 alpha){const float step=size*.25f;const auto visible=[&](int x,int y){const float l=cx-size+x*step,t=cy-size+y*step;return l+step>view.left && l<view.right && t+step>view.top && t<view.bottom;};for(int y=0;y<8;++y)for(int x=0;x<8;++x)if(visible(x,y))CStreaming::RequestTxd(gRadarTxdIds[x+y*8],STREAMFLAGS_DONT_REMOVE|STREAMFLAGS_DEPENDENCY);CStreaming::LoadAllRequestedModels(false);Re3HudStyle style{sizeof(style)};if(!Style(style))return;const auto c=style.radar_background;CSprite2d::DrawRect(view,CRGBA(c.r,c.g,c.b,255));RwRenderStateSet(rwRENDERSTATETEXTUREFILTER,(void*)rwFILTERLINEAR);for(int y=0;y<8;++y)for(int x=0;x<8;++x){if(!visible(x,y))continue;auto* slot=CTxdStore::GetSlot(gRadarTxdIds[x+y*8]);auto* texture=slot&&slot->texDict?GetFirstTexture(slot->texDict):nullptr;if(!texture)continue;auto* raster=Gta2kAlphaRadarRaster(texture,x+y*8,true);if(!raster)continue;const float left=cx-size+x*step,top=cy-size+y*step;RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE,(void*)TRUE);CSprite2d::SetVertices(CRect(left,top,left+step,top+step),CRGBA(255,255,255,alpha),CRGBA(255,255,255,alpha),CRGBA(255,255,255,alpha),CRGBA(255,255,255,alpha),0,0,1,0,0,1,1,1);RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN,CSprite2d::GetVertices(),4);}}
uint32 Gta2kObjectiveBlipColour(int index,uint32 original){if(index<0 || index>=NUMRADARBLIPS)return original;const auto& b=CRadar::ms_RadarTrace[index];if(!b.m_bInUse || b.m_eRadarSprite!=RADAR_SPRITE_NONE)return original;const bool entity=(b.m_eBlipType==BLIP_CAR || b.m_eBlipType==BLIP_CHAR || b.m_eBlipType==BLIP_OBJECT) && (b.m_eBlipDisplay==BLIP_DISPLAY_BOTH || b.m_eBlipDisplay==BLIP_DISPLAY_MARKER_ONLY);return Colour(entity || b.m_nColor==RADAR_TRACE_RED?RE3_HUD_CUE:RE3_HUD_OBJECTIVE,original);}
bool Gta2kObjectiveBlipVisible(int index){const auto* s=Service();if(!s || index<0 || index>=NUMRADARBLIPS)return true;const auto& b=CRadar::ms_RadarTrace[index];if(!b.m_bInUse || b.m_eRadarSprite!=RADAR_SPRITE_NONE)return true;switch(b.m_eBlipType){case BLIP_CAR:case BLIP_CHAR:case BLIP_OBJECT:case BLIP_COORD:case BLIP_CONTACT_POINT:return s->blip_visible(s->user,CTimer::GetTimeInMillisecondsPauseMode())!=0;default:return true;}}
uint32 Gta2kMissionGpsBlipColour(int index,uint32 original){return index>=0 && index<NUMRADARBLIPS && CRadar::ms_RadarTrace[index].m_bInUse?Colour(RE3_HUD_MISSION_GPS,original):original;}
CRGBA Gta2kObjectiveRGBA(CRGBA c){return Unpack(Colour(RE3_HUD_OBJECTIVE,Packed(c)));}
CRGBA Gta2kWaypointGpsRGBA(CRGBA c){return Unpack(Colour(RE3_HUD_WAYPOINT_GPS,Packed(c)));}
CRGBA Gta2kArrowRGBA(){return Unpack(Colour(RE3_HUD_ARROW,0xffff00ff));}
CRGBA Gta2kMoneyClockRGBA(){return Unpack(Colour(RE3_HUD_MONEY,0xffff00ff));}
void Gta2kDrawObjectiveWaypoint(CSprite2d& original,const CRect& bounds,uint8 alpha){
    if(BetaNavigation()){
        original.Draw(bounds,Unpack(Colour(RE3_HUD_WAYPOINT,0xffffff00u|alpha)));
        return;
    }
    Re3HudStyle style{sizeof(style)};if(Style(style) && style.waypoint_tint && original.m_pTexture){auto* texture=Transform(waypoint,original.m_pTexture,style.palette_key,RE3_HUD_WAYPOINT_PIXELS);if(texture!=original.m_pTexture){CSprite2d sprite;sprite.m_pTexture=texture;sprite.Draw(bounds,Unpack(Colour(RE3_HUD_WAYPOINT,0x9d201a00|alpha)));sprite.m_pTexture=nullptr;return;}}original.Draw(bounds,CRGBA(255,255,255,alpha));}
CRGBA WorldColour(uint16 type,CRGBA original){const uint32 packed=Packed(original);const bool red=(packed>>24)>0 && (packed>>24)>((packed>>16)&255)*2 && (packed>>24)>((packed>>8)&255)*3/2;return Unpack(Colour(type==MARKERTYPE_ARROW && !red?RE3_HUD_WORLD_ARROW:RE3_HUD_CUE,packed));}
void Gta2kPlaceObjectiveMarker(uint32 id,uint16 type,CVector& pos,float size,uint8 r,uint8 g,uint8 b,uint8 a,uint16 period,float fraction,int16 rotate){const auto c=WorldColour(type,CRGBA(r,g,b,a));C3dMarkers::PlaceMarker(id,type,pos,size,c.r,c.g,c.b,c.a,period,fraction,rotate);}
void Gta2kPlaceEntityObjectiveMarker(uint32 id,uint16 type,CVector& pos,float size,uint8 r,uint8 g,uint8 b,uint8 a,uint16 period,float fraction,int16 rotate){if(!BetaNavigation() && !Service()){C3dMarkers::PlaceMarker(id,type,pos,size,r,g,b,a,period,fraction,rotate);return;}Gta2kPlaceObjectiveMarker(id,type,pos,size,255,0,0,a,period,fraction,rotate);}
void Gta2kPlaceObjectiveMarkerSet(uint32 id,uint16 type,CVector& pos,float size,uint8 r,uint8 g,uint8 b,uint8 a,uint16 period,float fraction,int16 rotate){const auto c=WorldColour(type,CRGBA(r,g,b,a));if(Service() && type==MARKERTYPE_CYLINDER){if(auto* marker=C3dMarkers::PlaceMarker(id,type,pos,size,c.r,c.g,c.b,c.a,period,fraction,0))marker->m_Color.alpha=c.a;return;}C3dMarkers::PlaceMarkerSet(id,type,pos,size,c.r,c.g,c.b,c.a,period,fraction,rotate);}
void Re3HudRendererRelease(){Re3DialogueRelease();Re3ReloadCollectionRadar();Clear(waypoint);const auto* s=Service();if(s)s->renderer_release(s->user);pursuers.clear();}
void Re3HudReset(){Re3DialogueReset();const auto* s=Service();if(s)s->reset(s->user);}
bool Re3DrawCampaignLabel(uint32 role,const uint16* text,uint8 alpha){const auto* s=Service();if(!s)return false;const auto frame=Frame();if(role==RE3_HUD_VEHICLE_LABEL && frame.vehicle_banner)return true;CFont::DrawFonts();StateScope state;state.Overlay();const auto host=Host();return s->draw_label(s->user,&host,&frame,role,text,alpha)!=0;}
void Re3DrawCampaignDrivebyBanner(){if(Frame().vehicle_banner)Re3DrawCampaignLabel(RE3_HUD_VEHICLE_BANNER,CHud::m_pVehicleName,255);}
void Re3DrawCampaignNavigation(){
 const auto* service=Service();if(!service)return;auto* player=FindPlayerPed();std::array<Re3HudDestination,NUMRADARBLIPS> targets{};uint32_t count=0;
 for(int i=0;i<NUMRADARBLIPS;++i){const auto& blip=CRadar::ms_RadarTrace[i];if(!blip.m_bInUse)continue;CEntity* entity=nullptr;CVector pos;bool valid=false;
  switch(blip.m_eBlipType){case BLIP_CAR:entity=CPools::GetVehiclePool()->GetAt(blip.m_nEntityHandle);break;case BLIP_CHAR:entity=CPools::GetPedPool()->GetAt(blip.m_nEntityHandle);break;case BLIP_OBJECT:entity=CPools::GetObjectPool()->GetAt(blip.m_nEntityHandle);break;case BLIP_COORD:pos=blip.m_vecPos;valid=true;break;default:break;}
  if(entity && entity!=player && entity!=FindPlayerVehicle()){pos=entity->GetPosition();valid=true;}if(!valid)continue;
  const bool mission=blip.m_eBlipDisplay && blip.m_eRadarSprite==RADAR_SPRITE_NONE && blip.m_eBlipType!=BLIP_CONTACT_POINT;
  const bool waypoint=i==CRadar::GetActualBlipArrayIndex(CRadar::TargetMarkerId) && blip.m_eRadarSprite==RADAR_SPRITE_WAYPOINT;
  targets[count++]={i,blip.m_BlipIndex,mission?1u:0u,waypoint?1u:0u,pos.x,pos.y};
 }
 auto forward=TheCamera.GetForward();if(player && forward.x*forward.x+forward.y*forward.y<.001f)forward=player->GetForward();
 Re3HudNavigation frame{};frame.size=sizeof(frame);frame.frame_id=CTimer::GetFrameCounter();frame.dying=player && player->DyingOrDead();frame.cutscene=CCutsceneMgr::IsCutsceneProcessing();frame.replay=CReplay::IsPlayingBack();frame.menu=FrontEndMenuManager.m_bMenuActive;frame.photo=CPhotoMode::IsPhotoModeEnabled();frame.in_vehicle=player && player->InVehicle();frame.entering=player && player->EnteringCar();frame.exiting=player && player->GetPedState()==PED_EXIT_CAR;frame.on_mission=CTheScripts::IsPlayerOnAMission();frame.forward_x=forward.x;frame.forward_y=forward.y;frame.seconds=CTimer::GetTimeStepInSeconds();frame.hud=Frame();frame.target_count=count;frame.targets=targets.data();
 StateScope state;state.Overlay();RwRenderStateSet(rwRENDERSTATECULLMODE,(void*)rwCULLMODECULLNONE);const auto host=Host();service->draw_navigation(service->user,&host,&frame);
}
static Re3HudOverlayFrame OverlayFrame(){
 Re3HudOverlayFrame frame{};frame.size=sizeof(frame);frame.menu=FrontEndMenuManager.m_bMenuActive;frame.player=FindPlayerPed()!=nullptr;frame.code_pause=CTimer::m_CodePause;frame.user_pause=CTimer::m_UserPause;
#ifdef EX_PHOTO_MODE
 frame.photo=CPhotoMode::IsPhotoModeEnabled();
#endif
 frame.width=float(SCREEN_WIDTH);frame.height=float(SCREEN_HEIGHT);frame.monotonic_seconds=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();frame.cutscene=CCutsceneMgr::IsCutsceneProcessing()?1u:0u;frame.cutscene_logos=Re3SmaaSetting(3)>0?1u:0u;return frame;
}
void Re3CampaignPauseUpdate(){const auto* s=Service();if(!s || !s->pause_update)return;auto frame=OverlayFrame();frame.pause_pressed=CPad::GetPad(0)->GetCharJustDown('P');const auto action=s->pause_update(s->user,&frame);if(action==RE3_PAUSE_BEGIN)CTimer::StartUserPause();else if(action==RE3_PAUSE_END)CTimer::EndUserPause();}
void Re3CampaignPauseReset(){const auto* s=Service();if(s && s->pause_reset && s->pause_reset(s->user,FrontEndMenuManager.m_bMenuActive)==RE3_PAUSE_END)CTimer::EndUserPause();}
void Re3DrawCampaignOverlay(){Re3DialogueOverlay();const auto* s=Service();if(!s || !s->draw_overlay)return;CFont::DrawFonts();StateScope state;state.Overlay();const auto frame=OverlayFrame();const auto host=Host();s->draw_overlay(s->user,&host,&frame);}
bool Re3DrawCampaignLoading(float progress){const auto* s=Service();if(!s || !s->draw_loading)return false;CFont::DrawFonts();StateScope state;state.Overlay();const auto host=Host();return s->draw_loading(s->user,&host,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),progress)!=0;}
bool Re3CampaignFpsSetting(int setting){const auto* s=Service();return s && s->fps_setting && s->fps_setting(s->user,setting)!=0;}
bool Re3DrawCampaignSubtitle(const uint16* text){
 if(Re3DialogueDraw(text))return true;
 const auto* s=Service();if(!s || !s->subtitle_layout || !text)return false;
 Re3HudSubtitleInput in{sizeof(in),TheCamera.m_WideScreenOn?1u:0u,1,float(SCREEN_WIDTH),float(SCREEN_HEIGHT),SCREEN_SCALE_X(1.f),SCREEN_SCALE_Y(1.f),CFont::Details.scaleY};
 Re3HudSubtitleLayout layout{sizeof(layout)};if(!s->subtitle_layout(s->user,&in,&layout))return false;
 CFont::SetCentreOff();CFont::SetRightJustifyOff();CFont::SetJustifyOff();CFont::SetWrapx(layout.right);
 if(layout.centred){CFont::SetCentreOn();CFont::SetCentreSize(layout.width);}
 in.lines=uint32_t(CFont::GetNumberLines(layout.x,layout.y,const_cast<uint16*>(text)));if(!s->subtitle_layout(s->user,&in,&layout))return false;
 CFont::SetDropShadowPosition(1);CFont::SetDropColor(CRGBA(0,0,0,255));CFont::SetColor(CRGBA(235,235,235,255));
 CFont::PrintString(layout.x,layout.y,const_cast<uint16*>(text));CFont::SetDropShadowPosition(0);return true;
}
float Re3CampaignHelpWrap(float original){const auto* s=Service();if(!s || !s->help_wrap)return original;auto frame=Frame();if(frame.in_vehicle)frame.location_banner=0;return s->help_wrap(s->user,&frame,original);}
