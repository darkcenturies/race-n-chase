#include "common.h"
#include "TripSkipHost.h"
#include "CampaignService.h"
#include "Re3ModApi.h"
#include "DarkelHost.h"
#include "Frontend.h"
#include "Script.h"
#include "Radar.h"
#include "Stats.h"
#include "PlayerPed.h"
#include "PlayerInfo.h"
#include "Vehicle.h"
#include "World.h"
#include "CutsceneMgr.h"
#include "Replay.h"
#include "PhotoMode.h"
#include "Pad.h"
#include "Timer.h"
#include "Streaming.h"
#include "Collision.h"
#include "ColPoint.h"
#include "WaterLevel.h"
#include "Zones.h"
#include "Game.h"
#include "Camera.h"
#include "Font.h"
#include "FontHost.h"
#include "Pools.h"
#include "main.h"
#include <cstring>
#include <cmath>
#include <limits>
extern "C" const Re3ModApi* Re3GetModApi(uint32_t) noexcept;
namespace {
using Point=Re3DarkelPoint;using Token=Re3DarkelToken;
const Re3CampaignService*Campaign(){const auto*h=Re3GetModApi(1);if(!h||!h->service)return nullptr;const auto*c=static_cast<const Re3CampaignService*>(h->service("gta2k-campaign",1));return c&&c->version==1?c:nullptr;}
Point Copy(const CVector&p){return {p.x,p.y,p.z};}CVector Native(const Point&p){return CVector(p.x,p.y,p.z);}bool Finite(const Point*p){return p&&std::isfinite(p->x)&&std::isfinite(p->y)&&std::isfinite(p->z);}
bool Same(const Token&a,const Token&b){return a.identity&&a.identity==b.identity&&a.reference==b.reference&&a.kind==b.kind;}
Token CarToken(CVehicle*c){return c&&CPools::GetVehiclePool()?Token{CPools::GetVehicleRef(c),RE3_DARKEL_CAR,uint64_t(reinterpret_cast<uintptr_t>(c))}:Token{};}
Token playerToken{},vehicleToken{};uint64_t playerIdentity=0,vehicleIdentity=0,sequence=0;bool hashReady=false;uint32_t hash=0;
uint64_t Next(){if(++sequence==0)++sequence;return sequence;}
uint32_t ScriptHash(){if(!hashReady&&CTheScripts::MainScriptSize){const uint32_t begin=CTheScripts::GetSizeOfVariableSpace(),end=std::min(uint32_t(CTheScripts::MainScriptSize),uint32_t(sizeof(CTheScripts::ScriptSpace)));hash=2166136261u;if(begin>end)return hash;for(uint32_t i=begin;i<end;++i)hash=(hash^CTheScripts::ScriptSpace[i])*16777619u;hashReady=true;}return hash;}
uint32_t Frame(void*,Re3TripFrame*out){if(!out||out->size<sizeof(*out))return 0;*out={};out->size=sizeof(*out);out->waypoint_slot=-1;out->now=CTimer::GetTimeInMilliseconds();out->script_size=CTheScripts::MainScriptSize;out->script_hash=ScriptHash();out->passed=CStats::MissionsPassed;out->width=SCREEN_WIDTH;out->height=SCREEN_HEIGHT;
 if(const auto*c=Campaign()){const auto*name=c->save_namespace?c->save_namespace(c->user):"stock";if(name&&std::strlen(name)<sizeof(out->world))std::strcpy(out->world,name);}else std::strcpy(out->world,"stock");
 if(CTheScripts::IsPlayerOnAMission())out->flags|=RE3_TRIP_MISSION;for(auto*s=CTheScripts::pActiveScripts;s;s=s->next)if(s->m_bIsMissionScript){if(!out->mission_count)std::memcpy(out->mission,s->m_abScriptName,8);++out->mission_count;}
 if(CCutsceneMgr::IsCutsceneProcessing())out->flags|=RE3_TRIP_CUTSCENE;if(CReplay::IsPlayingBack())out->flags|=RE3_TRIP_REPLAY;if(CPhotoMode::IsPhotoModeEnabled())out->flags|=RE3_TRIP_PHOTO;if(CPad::GetPad(0)->DisablePlayerControls)out->flags|=RE3_TRIP_LOCKED;if(FrontEndMenuManager.m_bMenuActive)out->flags|=RE3_TRIP_MENU;if(CTimer::GetIsPaused())out->flags|=RE3_TRIP_PAUSED;if(CPad::GetPad(0)->GetCharJustDown('K'))out->flags|=RE3_TRIP_KEY;
 if(CRadar::TargetMarkerId>=0){out->flags|=RE3_TRIP_WAYPOINT;out->waypoint=Copy(CRadar::TargetMarkerPos);if(uint16(CRadar::TargetMarkerId)<NUMRADARBLIPS)out->waypoint_slot=CRadar::GetActualBlipArrayIndex(CRadar::TargetMarkerId);}
 auto*p=FindPlayerPed();if(!p)return 1;out->flags|=RE3_TRIP_PLAYER;if(p->DyingOrDead())out->flags|=RE3_TRIP_DEAD;const auto identity=Re3DarkelPedToken(p);if(!Same(identity,playerToken)){playerToken=identity;playerIdentity=Next();}out->player=playerIdentity;
 auto*car=FindPlayerVehicle();if(car){out->flags|=RE3_TRIP_VEHICLE;if(car->IsCar()&&car->pDriver==p)out->flags|=RE3_TRIP_DRIVER;const auto token=CarToken(car);if(!Same(token,vehicleToken)){vehicleToken=token;vehicleIdentity=Next();}out->vehicle=vehicleIdentity;out->model=car->GetModelIndex();out->position=Copy(car->GetPosition());out->forward=Copy(car->GetForward());out->foot_offset=car->GetDistanceFromCentreOfMassToBaseOfModel();}
 else{vehicleToken={};vehicleIdentity=0;out->model=-1;out->position=Copy(p->GetPosition());out->forward=Copy(p->GetForward());out->foot_offset=p->GetDistanceFromCentreOfMassToBaseOfModel();}return 1;
}
uint32_t Blips(void*,Re3TripBlip*out,uint32_t capacity){uint32_t count=0;for(int i=0;i<NUMRADARBLIPS;++i){const auto&b=CRadar::ms_RadarTrace[i];if(!b.m_bInUse)continue;if(out&&count<capacity)out[count]={i,uint32_t(RE3_TRIP_BLIP_ACTIVE|(b.m_eBlipType==BLIP_COORD?RE3_TRIP_BLIP_COORD:0)|(b.m_eRadarSprite==RADAR_SPRITE_NONE?RE3_TRIP_BLIP_NO_SPRITE:0)|((b.m_eBlipDisplay&BLIP_DISPLAY_BLIP_ONLY)?RE3_TRIP_BLIP_RADAR:0)),Copy(b.m_vecPos)};++count;}return count;}
struct Scene{uint64_t lease=0;Token player{},car{};CVector original;int level=0;} scene;
CPhysical* Entity(){auto*p=FindPlayerPed();if(!p||!Same(Re3DarkelPedToken(p),scene.player))return nullptr;auto*c=FindPlayerVehicle();if(scene.car.identity){if(!c||!Same(CarToken(c),scene.car)||!c->IsCar()||c->pDriver!=p)return nullptr;return c;}return c?nullptr:static_cast<CPhysical*>(p);}
uint64_t Begin(void*,const Point*at){if(scene.lease||!Finite(at))return 0;auto*p=FindPlayerPed();auto*c=FindPlayerVehicle();if(!p||(c&&(!c->IsCar()||c->pDriver!=p)))return 0;scene={Next(),Re3DarkelPedToken(p),CarToken(c),FindPlayerEntity()->GetPosition(),int(CGame::currLevel)};auto requested=Native(*at);CGame::currLevel=CTheZones::GetLevelFromPosition(&requested);CCollision::SortOutCollisionAfterLoad();CStreaming::LoadScene(requested);return scene.lease;}
void End(void*,uint64_t lease,uint32_t restore){if(!lease||lease!=scene.lease)return;if(restore){CGame::currLevel=decltype(CGame::currLevel)(scene.level);CCollision::SortOutCollisionAfterLoad();CStreaming::LoadScene(scene.original);}scene={};}
uint32_t Vertical(void*,const Point*top,float bottom,Point*out,float*normal,float*water){if(!Finite(top)||!std::isfinite(bottom)||!out||!normal||!water)return 0;CColPoint hit{};CEntity*entity=nullptr;if(!CWorld::ProcessVerticalLine(Native(*top),bottom,hit,entity,true,false,false,true,false,false,nullptr))return 0;*out=Copy(hit.point);*normal=hit.normal.z;*water=-std::numeric_limits<float>::infinity();if(!CWaterLevel::GetWaterLevel(top->x,top->y,hit.point.z,water,true))*water=-std::numeric_limits<float>::infinity();return 1;}
uint32_t Move(void*,uint64_t lease,const Point*at,float heading,float fade){if(!lease||lease!=scene.lease||!Finite(at)||!std::isfinite(heading)||!std::isfinite(fade)||fade<0||fade>10)return 0;auto*entity=Entity();if(!entity)return 0;entity->Teleport(Native(*at));entity->SetHeading(heading);entity->m_vecMoveSpeed=CVector(0,0,0);entity->m_vecTurnSpeed=CVector(0,0,0);if(!scene.car.identity){auto*p=FindPlayerPed();p->m_fRotationCur=p->m_fRotationDest=heading;}TheCamera.RestoreWithJumpCut();TheCamera.Fade(fade,FADE_IN);return 1;}
void Text(void*,const Re3MenuText*t,uint32_t shadow,Re3MenuColour c){if(!t||t->size<sizeof(*t)||!t->text||shadow>8)return;const auto saved=CFont::Details;CFont::SetFontStyle(FONT_BANK);CFont::SetScale(t->scale_x,t->scale_y);CFont::SetCentreOn();CFont::SetCentreSize(t->width);CFont::SetBackgroundOff();CFont::SetColor(CRGBA(t->colour.r,t->colour.g,t->colour.b,t->colour.a));CFont::SetDropShadowPosition(shadow);CFont::SetDropColor(CRGBA(c.r,c.g,c.b,c.a));CFont::PrintString(t->x,t->y,const_cast<wchar*>(reinterpret_cast<const wchar*>(t->text)));CFont::DrawFonts();CFont::Details=saved;}
Re3TripHost host{sizeof(host),1,nullptr,Frame,Blips,Begin,End,Vertical,Move,Text};
}
const Re3TripSkipService* Re3TripSkipApi(){const auto*c=Campaign();if(!c||c->size<RE3_CAMPAIGN_BYTES_THROUGH(trip_skip)||!c->trip_skip)return nullptr;const auto*s=c->trip_skip;return s->size>=sizeof(*s)&&s->version==1?s:nullptr;}
const Re3TripHost* Re3TripSkipNative(){return &host;}
void Re3TripSkipUpdate(){if(const auto*s=Re3TripSkipApi())s->update(s->user,&host);}
void Re3TripSkipReset(){if(const auto*s=Re3TripSkipApi())s->reset(s->user);End(nullptr,scene.lease,1);hashReady=false;playerToken=vehicleToken={};playerIdentity=vehicleIdentity=0;}
void Re3TripSkipDraw(){if(const auto*s=Re3TripSkipApi()){Re3FontScope font(RE3_FONT_NOTICE);s->draw(s->user,&host);}}
bool Re3TripSkipRequest(bool mission){const auto*s=Re3TripSkipApi();return s&&s->request(s->user,&host,mission);}
const char* Re3TripSkipStatus(){const auto*s=Re3TripSkipApi();return s?s->status(s->user):"Trip skip is unavailable.";}
