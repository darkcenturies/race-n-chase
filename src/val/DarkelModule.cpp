#include "DarkelModule.h"
#include "OptionalMod.h"
#include "DarkelSceneModule.h"
#include "DarkelMissionModule.h"
#include "DarkelRewardModule.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
namespace {
constexpr int ChokeId=0x6D00;
struct Reaction {Re3DarkelToken actor{};uint32_t chokeUntil=0,panicUntil=0,immuneUntil=0,phase=0;Re3DarkelPoint origin{};};
std::array<Reaction,32> reactions{};
std::string gasFile;
bool enabled=true,reported=false;
bool Same(const Re3DarkelToken& a,const Re3DarkelToken& b){return a.identity && a.reference==b.reference && a.kind==b.kind && a.identity==b.identity;}
bool Valid(const Re3DarkelGasHost* h){return h && h->size>=sizeof(*h) && h->version==1 && h->ped && h->line_of_sight && h->random && h->choke && h->action;}
bool Point(const Re3DarkelPoint& p){return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);}
// Differences rather than unsigned ordering keep the 32-bit native clock's
// wraparound harmless for these short, bounded lifetimes.
bool Before(uint32_t now,uint32_t deadline){return int32_t(now-deadline)<0;}
void Action(const Re3DarkelGasHost& h,Reaction& r,uint32_t action,uint32_t duration=0){h.action(h.user,&r.actor,action,&r.origin,duration,ChokeId);}
void Release(const Re3DarkelGasHost& h,Reaction& r){
 Re3DarkelPed p{};if(r.actor.identity && h.ped(h.user,&r.actor,&p)){
  Action(h,r,RE3_DARKEL_PED_FADE);
  if((r.phase==1 && (p.flags&RE3_DARKEL_PAUSE_STATE)) || (r.phase==2 && (p.flags&RE3_DARKEL_PANIC_STATE) && !(p.flags&RE3_DARKEL_FIRE)))Action(h,r,RE3_DARKEL_PED_RELEASE);
 }
 r={};
}
void Panic(const Re3DarkelGasHost& h,Reaction& r,uint32_t now){Action(h,r,RE3_DARKEL_PED_PANIC,10000);r.phase=2;r.panicUntil=now+10000;r.immuneUntil=now+14000;}
void Expose(void*,const Re3DarkelGasHost* h,const Re3DarkelPed* actor,const Re3DarkelPoint* origin,uint32_t now){
 if(!enabled || !Valid(h) || !actor || !origin || !Point(*origin) || actor->token.kind!=RE3_DARKEL_PED)return;
 Re3DarkelPed p{};if(!h->ped(h->user,&actor->token,&p) || !Same(actor->token,p.token) || !Point(p.position))return;
 constexpr uint32_t prohibited=RE3_DARKEL_PLAYER|RE3_DARKEL_DEAD|RE3_DARKEL_IN_VEHICLE|RE3_DARKEL_FIREPROOF|RE3_DARKEL_FIRE|RE3_DARKEL_MISSION_ACTOR;
 if((p.flags&prohibited) || (p.flags&(RE3_DARKEL_IN_CONTROL|RE3_DARKEL_STANDING|RE3_DARKEL_CLUMP))!=(RE3_DARKEL_IN_CONTROL|RE3_DARKEL_STANDING|RE3_DARKEL_CLUMP))return;
 for(auto& r:reactions)if(Same(r.actor,p.token)){if(r.phase || Before(now,r.immuneUntil))return;Release(*h,r);break;}
 Reaction* available=nullptr;
 for(auto& r:reactions){Re3DarkelPed check{};if(!r.actor.identity || !h->ped(h->user,&r.actor,&check)){available=&r;break;}}
 if(!available)return;
 auto from=*origin,to=p.position;from.z+=.6f;to.z+=.6f;if(!h->line_of_sight(h->user,&from,&to))return;
 const float randomDuration=h->random(h->user,1000,2000),randomSpeed=h->random(h->user,.8f,1.1f);
 if(!std::isfinite(randomDuration) || !std::isfinite(randomSpeed))return;
 *available={p.token,now+uint32_t(std::clamp(randomDuration,1000.f,2000.f)),0,0,1,*origin};
 const Re3DarkelAnimation animation{sizeof(animation),gasFile.c_str(),"dkgas","dkgas_choke",ChokeId,4.f,std::clamp(randomSpeed,.8f,1.1f),now+3000};
 if(!h->choke(h->user,&p.token,&animation)){
  if(!reported){reported=true;if(h->log)h->log(h->user,"Darkel GAS_CWR unavailable; retaining native panic without a substitute choke animation.");}
  Panic(*h,*available,now);
 }
}
void Update(void*,const Re3DarkelGasHost* h,uint32_t now){
 if(!Valid(h))return;
 for(auto& r:reactions){
  if(!r.actor.identity)continue;Re3DarkelPed p{};
  if(!h->ped(h->user,&r.actor,&p)){r={};continue;}
  if(!enabled || (p.flags&(RE3_DARKEL_DEAD|RE3_DARKEL_IN_VEHICLE|RE3_DARKEL_MISSION_ACTOR|RE3_DARKEL_FIRE))){Release(*h,r);continue;}
  if(r.phase==1){
   if(!(p.flags&RE3_DARKEL_PAUSE_STATE)){Release(*h,r);continue;}
   if(Before(now,r.chokeUntil)){Action(*h,r,RE3_DARKEL_PED_HOLD);continue;}
   Action(*h,r,RE3_DARKEL_PED_FADE);Action(*h,r,RE3_DARKEL_PED_RESTORE);Panic(*h,r,now);
  }else if(r.phase==2){
   if(!(p.flags&RE3_DARKEL_PANIC_STATE)){Release(*h,r);continue;}
   if(!Before(now,r.panicUntil)){Action(*h,r,RE3_DARKEL_PED_RELEASE);r.phase=0;}
  }else if(!Before(now,r.immuneUntil))Release(*h,r);
 }
}
void Reset(void*,const Re3DarkelGasHost* h){if(Valid(h))for(auto& r:reactions)Release(*h,r);else reactions={};}
uint32_t Phase(void*,const Re3DarkelToken* token){if(token)for(const auto& r:reactions)if(Same(r.actor,*token))return r.phase;return 0;}
uint32_t Enabled(void*){return enabled && CampaignCollectionEnabled("valkyrie-darkel-missions",true) ? 1u : 0u;}
bool SaveIdentity(const char* path,uint64_t& hash,uint64_t& size){
 if(!path || !*path)return false;std::ifstream in(std::filesystem::u8path(path),std::ios::binary);if(!in)return false;
 hash=14695981039346656037ull;size=0;std::array<char,4096> bytes{};
 while(in.read(bytes.data(),bytes.size()) || in.gcount())for(std::streamsize i=0;i<in.gcount();++i){hash^=uint8_t(bytes[size_t(i)]);hash*=1099511628211ull;++size;}
 return in.eof() && size>0;
}
bool Progress(const Re3DarkelProgress* p){return p && p->size>=sizeof(*p) && p->completed<32 && p->jars>=0 && p->jars<=99 && p->rockets>=0 && p->rockets<=999 && p->selection>=0 && p->selection<=2;}
uint32_t Save(void*,const char* path,const Re3DarkelProgress* p){try{
 if(!Progress(p))return 0;uint64_t hash=0,size=0;if(!SaveIdentity(path,hash,size))return 0;
 auto sidecar=std::filesystem::u8path(path);sidecar+=".darkel";std::ofstream out(sidecar,std::ios::trunc);
 out<<"DKSTRAND3 "<<size<<' '<<hash<<' '<<p->completed<<' '<<p->jars<<' '<<p->rockets<<' '<<p->selection<<'\n';out.close();return out?1u:0u;
 }catch(...){return 0;}}
uint32_t Load(void*,const char* path,Re3DarkelProgress* result){try{
 if(!result || result->size<sizeof(*result))return 0;*result={sizeof(*result),0,0,0,0};
 uint64_t hash=0,size=0,storedHash=0,storedSize=0;if(!SaveIdentity(path,hash,size))return 0;
 auto sidecar=std::filesystem::u8path(path);sidecar+=".darkel";std::error_code ec;
 if(!std::filesystem::is_regular_file(sidecar,ec) || std::filesystem::file_size(sidecar,ec)>512 || ec)return 0;
 std::ifstream in(sidecar);std::string format,extra;Re3DarkelProgress p{sizeof(p),0,0,0,0};
 if(!(in>>format>>storedSize>>storedHash>>p.completed>>p.jars) || storedHash!=hash || storedSize!=size)return 0;
 if(format=="DKSTRAND3"){if(!(in>>p.rockets>>p.selection))return 0;}
 else if(format=="DKSTRAND2"){if(p.jars>3)return 0;p.rockets=(p.completed&1)?5:0;}
 else return 0;
 if(!Progress(&p) || (in>>extra))return 0;*result=p;return 1;
 }catch(...){return 0;}}
Re3DarkelService service{sizeof(Re3DarkelService),1,nullptr,Enabled,Expose,Update,Reset,Phase,Save,Load,nullptr,nullptr,nullptr,nullptr};
}
void CampaignDarkelStart(const std::filesystem::path& root){
 reactions={};reported=false;enabled=true;gasFile=(root/"modloader/valkyrie-darkel-missions/anim/darkel-gas.ifp").u8string();
 CampaignDarkelMissionStart();service.missions=CampaignDarkelMissionApi();
 service.weapons=nullptr;
 CampaignDarkelRewardStart();service.rewards=CampaignDarkelRewardApi();
 CampaignDarkelSceneStart(root);service.scenes=CampaignDarkelSceneApi();
#ifdef _WIN32
 auto ini=root/"gta-2k.ini";if(!std::filesystem::exists(ini))ini=root/"modloader/valkyrie-resources/gta-2k.ini";
 enabled=GetPrivateProfileIntW(L"Experimental",L"DarkelMissions",1,ini.c_str())!=0;
#endif
 if(CampaignCollectionState("valkyrie-darkel-missions")<0)enabled=enabled && CampaignOptionalMod("valkyrie-darkel-missions");
}
void CampaignDarkelReset(){reactions={};}
const Re3DarkelService* CampaignDarkelApi(){return &service;}
