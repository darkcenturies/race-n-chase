#include "GirlsModule.h"
#include "../source/OpeningScenePolicy.h"
#include <array>
#include <string>
#include <cstring>
#include <cmath>
#include <cctype>
namespace {
using V=Re3CharacterVector;
constexpr uint32_t Entry=12486,Passed=15165,Failed=15331,BodySize=16724,GreetingTime=7000;
bool betaStoryOnly=false;
constexpr uint64_t OriginalBodyHash=0xf1311934c26fc4a8ull;
// The Beamer script changes five model operands in EIGHT, preserving the pickup entry and exits.
constexpr uint64_t BeamerBodyHash=0x084593f4616dd718ull;
constexpr const char* Greeting="Hi take us to the Red Light District please, we'll be ever so 'grateful'!";
const V club{908,-425,15},anchors[]={{1158,-536,20},{1383,-392,15}};
const Re3GirlsModel models[]={{-1,1,"misty",RE3_GIRLS_SPECIAL},{39,-1,"",RE3_GIRLS_PROSTITUTE}};
enum Phase{Collect,BoardMisty,BoardTrixie,Return,Leave};Phase phase=Collect;
uint32_t owner=0,phaseAt=0,lastPrint=0;int32_t destination=-1,blips[]={-1,-1};Re3GirlsToken boarding{-1,0};bool collected[2]{};std::string objective;
bool Valid(const Re3GirlsHost* h){return h&&h->size>=sizeof(*h)&&h->read_mission&&h->script_active&&h->script_jump&&h->variable&&h->frame&&h->car&&h->scene&&h->ground&&h->models&&h->spawn&&h->actor&&h->blip&&h->clear_blip&&h->message&&h->marker;}
void ClearBlip(const Re3GirlsHost* h,int32_t& handle){if(handle!=-1)h->clear_blip(h->user,handle);handle=-1;}
void ClearText(const Re3GirlsHost* h){if(!objective.empty())h->message(h->user,objective.c_str(),0,1);objective.clear();h->message(h->user,Greeting,0,1);}
void Clear(void*,const Re3GirlsHost* h){if(!Valid(h))return;ClearBlip(h,destination);for(unsigned i=0;i<2;++i){ClearBlip(h,blips[i]);h->actor(h->user,i,RE3_GIRLS_RELEASE);}ClearText(h);if(owner)h->models(h->user,models,2,0);owner=lastPrint=phaseAt=0;boarding={-1,0};phase=Collect;collected[0]=collected[1]=false;}
void Finish(const Re3GirlsHost* h,uint32_t id,bool success){Clear(nullptr,h);h->script_jump(h->user,id,success?Passed:Failed);}
void Change(Phase next,uint32_t now){phase=next;phaseAt=now;}
void PedBlip(const Re3GirlsHost* h,unsigned i){if(blips[i]==-1)blips[i]=h->blip(h->user,int32_t(i),nullptr,1,3);}
void Print(const Re3GirlsHost* h,const char* message,uint32_t now){const auto next="~g~"+std::string(message);if(next==objective&&now-lastPrint<4000)return;if(!objective.empty())h->message(h->user,objective.c_str(),0,1);objective=next;lastPrint=now;h->message(h->user,objective.c_str(),5000,0);}
bool Same(const char* a,const char* b){for(unsigned i=0;i<9;++i){if(std::tolower(static_cast<unsigned char>(a[i]))!=std::tolower(static_cast<unsigned char>(b[i])))return false;if(!a[i])return true;}return false;}
bool Supported(const Re3GirlsScript& script,const Re3GirlsHost* h){if(!script.mission||!Same(script.name,"EIGHT")||!gta2k::campaign::SupportedMainSize(script.main_size)||script.mission_flag!=828||script.mission_count!=80)return false;
    std::array<uint8_t,BodySize> bytes{};
    if(!h->read_mission(h->user,0,bytes.data(),uint32_t(bytes.size())))return false;
    uint64_t hash=14695981039346656037ull;
    for(auto byte:bytes){hash^=byte;hash*=1099511628211ull;}
    // Beta Story retains the EIGHT entry, exits and cleanup globals, with its own intro edits.
    if(betaStoryOnly)
        return script.main_size==108797 && (hash==0x7647f6142f054a91ull || hash==0x5fcd9d00ac4034e1ull);
    return hash==OriginalBodyHash || (script.main_size==126304 && hash==BeamerBodyHash);
}
bool Spawn(const Re3GirlsHost* h,const Re3GirlsFrame& frame){if(frame.free_peds<4||frame.free_cleanup<2)return false;
    struct Scope{const Re3GirlsHost* host;Scope(const Re3GirlsHost* h):host(h){h->scene(h->user,RE3_GIRLS_SCENE_BEGIN,nullptr);}~Scope(){host->scene(host->user,RE3_GIRLS_SCENE_END,nullptr);}} scope(h);
    std::array<V,2> positions{anchors[0],anchors[1]};for(unsigned i=0;i<2;++i){auto& at=positions[i];h->scene(h->user,RE3_GIRLS_SCENE_LOAD,&at);float z;if(!h->ground(h->user,&at,i==0?at.z+2:1000,&z)||(i==0&&z<at.z-2))return false;at.z=z+1;}
    if(!h->models(h->user,models,2,1))return false;for(unsigned i=0;i<2;++i){if(!h->spawn(h->user,i,&models[i],&positions[i],(i?71.565f:180.f)*.01745329251994329577f))return false;PedBlip(h,i);}return true;
}
bool Near(V a,V b,float range){return std::abs(a.x-b.x)<range&&std::abs(a.y-b.y)<range;}
bool Alive(const Re3GirlsPed& p){return (p.flags&(RE3_GIRLS_PRESENT|RE3_GIRLS_ALIVE))==(RE3_GIRLS_PRESENT|RE3_GIRLS_ALIVE);}
bool SameCar(const Re3GirlsToken& a,const Re3GirlsToken& b){return a.reference>=0&&a.reference==b.reference&&a.identity==b.identity;}
uint32_t Command(void*,const Re3GirlsScript* script,const Re3GirlsHost* h) noexcept{try{
    if(!script||script->size<sizeof(*script)||!script->id||!Valid(h))return 0;if(owner&&script->id==owner&&script->ip!=Entry)Clear(nullptr,h);if(script->ip!=Entry)return 0;
    Re3GirlsFrame f{};f.size=sizeof(f);if(!h->frame(h->user,&f))return 0;
    if(!owner){if(!Supported(*script,h))return 0;owner=script->id;Change(Collect,f.now);if(!h->variable(h->user,6192,-1)||!Spawn(h,f)){Finish(h,script->id,false);return 0;}if(!h->frame(h->user,&f)){Finish(h,script->id,false);return 0;}}
    if(script->id!=owner)return 0;if(!Alive(f.player)||!Alive(f.girls[0])||!Alive(f.girls[1])){Finish(h,script->id,false);return 0;}
    if(phase==BoardMisty||phase==BoardTrixie){const unsigned i=phase==BoardMisty?0:1;Re3GirlsCar car{};if(!h->car(h->user,&boarding,&car)||!car.valid){Finish(h,script->id,false);return 0;}
        if((f.girls[i].flags&RE3_GIRLS_IN_CAR)&&SameCar(f.girls[i].car,boarding)){ClearBlip(h,blips[i]);collected[i]=true;Change(Collect,f.now);}else if(f.now-phaseAt>30000){h->actor(h->user,i,RE3_GIRLS_RETRY);Change(Collect,f.now);}return 1;
    }
    if(phase==Leave){if(!(f.girls[0].flags&RE3_GIRLS_IN_CAR)&&!(f.girls[1].flags&RE3_GIRLS_IN_CAR)){Finish(h,script->id,true);return 0;}if(f.now-phaseAt>15000){Finish(h,script->id,false);return 0;}return 1;}
    for(unsigned i=0;i<2;++i)if(collected[i]&&!(f.girls[i].flags&RE3_GIRLS_FOLLOWING)){collected[i]=false;PedBlip(h,i);ClearBlip(h,destination);ClearText(h);Change(Collect,f.now);Print(h,"Hey wait for me!",f.now);}
    if(collected[0]&&collected[1]){if(phase!=Return){Change(Return,f.now);if(destination==-1)destination=h->blip(h->user,-1,&club,5,3);ClearText(h);h->message(h->user,Greeting,GreetingTime,0);}if(f.now-phaseAt>=GreetingTime)Print(h,"Take the girls back to Luigi's Club.",f.now);
        bool arrived=Near(f.player.position,club,4)&&f.player.speed<.025f;for(const auto& girl:f.girls)arrived=arrived&&Near(girl.position,club,4)&&girl.speed<.025f;
        if(arrived){ClearBlip(h,destination);ClearText(h);for(unsigned i=0;i<2;++i)h->actor(h->user,i,RE3_GIRLS_LEAVE);Change(Leave,f.now);}return 1;
    }
    if(!f.car.valid){Print(h,"Get a vehicle and get on with the mission!",f.now);return 1;}Print(h,"Pick up Misty and Trixie.",f.now);
    for(unsigned i=0;i<2;++i){if(collected[i]||!Near(f.car.position,f.girls[i].position,8)||f.car.speed>=.025f)continue;if(f.car.passengers>=f.car.seats){Print(h,"The car's not big enough. Get another one!",f.now);break;}h->actor(h->user,i,RE3_GIRLS_FOLLOW);boarding=f.car.token;Change(i?BoardTrixie:BoardMisty,f.now);break;}return 1;
}catch(...){if(owner&&Valid(h)){const auto id=owner;Finish(h,id,false);}return 0;}}
void Update(void*,const Re3GirlsHost* h){if(owner&&Valid(h)&&!h->script_active(h->user,owner,Entry))Clear(nullptr,h);}
void Draw(void*,const Re3GirlsHost* h){if(!owner||phase!=Return||destination==-1||!Valid(h))return;const Re3GirlsMarker marker{0x47324c4d,club,8,255,0,0,128,2048,.2f};h->marker(h->user,&marker);}
const Re3GirlsService api{sizeof(api),1,nullptr,Command,Update,Clear,Draw};
}
void CampaignGirlsStart(bool betaStory){betaStoryOnly=betaStory;owner=phaseAt=lastPrint=0;phase=Collect;destination=blips[0]=blips[1]=-1;boarding={-1,0};collected[0]=collected[1]=false;objective.clear();}
const Re3GirlsService* CampaignGirlsApi(){return &api;}
