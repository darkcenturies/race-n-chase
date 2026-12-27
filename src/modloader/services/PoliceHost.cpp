#include "common.h"
#include "PoliceHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "MenuHost.h"
#include "Radar.h"
#include "Pools.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "Vehicle.h"
#include "Camera.h"
#include "Frontend.h"
#include "Sprite2d.h"
#include "ModelIndices.h"
#include "main.h"
#include <vector>
#include <array>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
uint64_t Re3MenuCopyRasterImage(RwRaster*,Re3MenuImage*);
namespace {
const Re3PoliceService* Service(){const auto* api=Re3GetModApi(1);if(!api)return nullptr;const auto* c=static_cast<const Re3CampaignService*>(api->service("gta2k-campaign",1));if(!c || c->size<RE3_CAMPAIGN_BYTES_THROUGH(police) || !c->police)return nullptr;return c->police->size>=sizeof(Re3PoliceService) && c->police->version==1?c->police:nullptr;}
uint64_t Image(void*,Re3MenuImage* out){const auto* texture=CRadar::CopcarSprite.m_pTexture;return texture?Re3MenuCopyRasterImage(texture->raster,out):0;}
struct States {
 static constexpr int names[]={rw::TEXTUREFILTER,rw::TEXTUREADDRESSU,rw::TEXTUREADDRESSV,rw::ZTESTENABLE,rw::ZWRITEENABLE,rw::VERTEXALPHA,rw::SRCBLEND,rw::DESTBLEND};
 std::array<rw::uint32,8> saved{};RwRaster* raster=nullptr;
 States(){for(size_t i=0;i<saved.size();++i)saved[i]=rw::GetRenderState(names[i]);RwRenderStateGet(rwRENDERSTATETEXTURERASTER,&raster);rw::SetRenderState(rw::TEXTUREFILTER,rw::Texture::LINEAR);rw::SetRenderState(rw::VERTEXALPHA,TRUE);rw::SetRenderState(rw::SRCBLEND,rw::BLENDSRCALPHA);rw::SetRenderState(rw::DESTBLEND,rw::BLENDINVSRCALPHA);}
 ~States(){for(size_t i=0;i<saved.size();++i)rw::SetRenderState(names[i],saved[i]);RwRenderStateSet(rwRENDERSTATETEXTURERASTER,raster);}
};
}
void Re3PoliceRadarDraw(){try{
 const auto* s=Service();auto* pool=CPools::GetVehiclePool();if(!s || !s->draw || !pool || CMenuManager::bMenuMapActive)return;
 std::vector<Re3PoliceVehicle> vehicles;vehicles.reserve(pool->GetSize());
 for(int i=0;i<pool->GetSize();++i){auto* car=pool->GetSlot(i);if(!car)continue;Re3PoliceVehicle fact{};
  if(car->IsCar())fact.flags|=RE3_POLICE_CAR;if(car->IsLawEnforcementVehicle())fact.flags|=RE3_POLICE_LAW;if(car==FindPlayerVehicle())fact.flags|=RE3_POLICE_PLAYER;if(car->GetStatus()==STATUS_WRECKED)fact.flags|=RE3_POLICE_WRECKED;
  for(const auto& blip:CRadar::ms_RadarTrace)if(blip.m_bInUse && blip.m_eBlipType==BLIP_CAR && blip.m_nEntityHandle==pool->GetIndex(car) && (blip.m_eBlipDisplay==BLIP_DISPLAY_BLIP_ONLY || blip.m_eBlipDisplay==BLIP_DISPLAY_BOTH)){fact.flags|=RE3_POLICE_SCRIPTED;break;}
  switch(car->GetModelIndex()){case MI_FBICAR:fact.kind=1;break;case MI_ENFORCER:fact.kind=2;break;case MI_BARRACKS:fact.kind=3;break;case MI_RHINO:fact.kind=4;break;default:break;}
  CVector2D point;const auto& p=car->GetPosition();CRadar::TransformRealWorldPointToRadarSpace(point,CVector2D(p.x,p.y));fact.x=point.x;fact.y=point.y;fact.health=car->m_fHealth;fact.angle=car->GetForward().Heading()-(PI+TheCamera.GetForward().Heading());vehicles.push_back(fact);
 }
 CVector2D centre,x,y;CRadar::TransformRadarPointToScreenSpace(centre,CVector2D(0,0));CRadar::TransformRadarPointToScreenSpace(x,CVector2D(1,0));CRadar::TransformRadarPointToScreenSpace(y,CVector2D(0,1));
 const Re3PoliceFrame frame{sizeof(frame),0,uint32_t(vehicles.size()),vehicles.data(),centre.x,centre.y,x.x-centre.x,x.y-centre.y,y.x-centre.x,y.y-centre.y,SCREEN_SCALE_X(8.f),SCREEN_SCALE_Y(8.f)};
 const Re3PoliceHost host{sizeof(host),1,nullptr,Re3MenuCanvas(),Image};States states;s->draw(s->user,&host,&frame);
 }catch(...){}}
void Re3PoliceRadarRelease(){const auto* s=Service();if(s && s->release)s->release(s->user);}
