#include "DarkelMissionModule.h"
#include "DarkelModule.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>
extern bool BetaVanBegin();
extern int BetaVanTick(uint32_t);
extern void BetaVanEnd();
extern bool BetaDarkelStory();
extern void BetaEndShot();
extern bool BetaShotActive();
extern bool BetaHoldShot(uint32_t);
extern void BetaStartShot(int,Re3DarkelPoint,uint32_t);
namespace {
using Point=Re3DarkelPoint;using Token=Re3DarkelToken;using Host=Re3DarkelMissionHost;using Frame=Re3DarkelMissionFrame;
constexpr Point meetingBase{1320,-366,15};
constexpr Point routeBases[]={{1320,-366,15},{1030,-425,16},{935,-690,16},{970,-220,18},{1331,-580,14}};
constexpr const char* names[]={"Bad Business","I Scream, You Scream","Scrap Metal","Attention Please","Bring Them Here"};
constexpr const char* briefings[]={"20 businessmen. Rocket launcher. 60 seconds. Reward: Minigun.","Lure four adults to an ice-cream van, then detonate it. Reward: Magnum.","Six marked cars. Supplied grenades. 90 seconds. Reward: a patched blast coat.","Hold three wanted stars in the dock yard for two minutes, then escape. Reward: a smoke-screen Mr Whoopee.","Deliver the marked FBI car, then the tank. Lose the police before each delivery. Reward: access to Darkel's cane routes."};
constexpr const char* rewards[]={"Minigun","Magnum","Patched blast coat","Smoke-screen Mr Whoopee","Cane-route access"};
constexpr uint32_t limits[]={60000,180000,90000,360000,600000};
constexpr int order[]={1,0};
struct Target{Token token{};bool credited=false;};
struct Car{Token token{};int blip=-1;bool credited=false;};
struct State {
 Point meeting=meetingBase,destination{};bool resolved=false,ownFlag=false,detonated=false,markerEntered=false;
 uint32_t completed=0,started=0,lureStarted=0,cooldown=0,resultUntil=0,lastScan=0,holdTime=0,holdLast=0;
 int contact=-1,destinationBlip=-1,job=-1,phase=0,score=0,briefJob=1,cutsceneJob=-1;
 uint64_t inventory=0;std::vector<Target> targets;std::vector<Car> cars;
 std::string message="Follow the cyan D outside a mission. Jobs are authored prototypes.",objective;
} s;
bool Same(const Token&a,const Token&b){return a.identity && a.identity==b.identity && a.kind==b.kind && a.reference==b.reference;}
Point Add(Point a,Point b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
float Distance(Point a,Point b,bool three=false){const float x=a.x-b.x,y=a.y-b.y,z=three?a.z-b.z:0;return std::sqrt(x*x+y*y+z*z);}
bool Before(uint32_t now,uint32_t deadline){return deadline && int32_t(now-deadline)<0;}
bool Enabled(){const auto* d=CampaignDarkelApi();return d->enabled(d->user)!=0;}
bool Valid(const Host* h){return h && h->size>=sizeof(*h) && h->version==1 && h->frame && h->ped && h->car && h->surface && h->sphere_clear && h->line_of_sight && h->road && h->load_scene && h->model && h->load_model && h->spawn_ped && h->spawn_car && h->remove && h->blow_up && h->blip && h->clear_blip && h->marker && h->take_inventory && h->restore_inventory && h->mission_flag && h->message && h->sound && h->player_action && h->frenzy;}
bool Read(const Host* h,Frame& f){f={};f.size=sizeof(f);return Valid(h) && h->frame(h->user,&f);}
bool Controllable(const Frame&f){return f.player.token.identity && !(f.player.flags&RE3_DARKEL_DEAD) && !(f.flags&(RE3_DM_REPLAY|RE3_DM_CUTSCENE|RE3_DM_CONTROLS));}
bool Available(const Frame&f){return (f.flags&RE3_DM_SUPPORTED) && Controllable(f) && !(f.flags&(RE3_DM_MISSION|RE3_DM_SCRIPT|RE3_DM_FRENZY)) && s.job<0;}
uint32_t Scene(const Host&h){return h.scene_state?h.scene_state(h.user):0;}
bool HasScene(const Host&h,int job=1){return h.scene_available && h.scene_start && h.scene_stop && h.scene_state && h.scene_available(h.user,job);}
Point Marker(const Host&h){return Add(s.meeting,{0,HasScene(h)?-2.2f:0.f,-1});}
int Next(){for(int job:order)if(!(s.completed&(1u<<job)))return job;return -1;}
void ClearBlip(const Host&h,int& b){if(b>=0)h.clear_blip(h.user,b);b=-1;}
void ClearObjective(const Host&h){if(!s.objective.empty())h.message(h.user,RE3_DM_CLEAR_MESSAGE,s.objective.c_str(),0,0);s.objective.clear();}
void Objective(const Host&h,const std::string&text){const auto styled=(BetaDarkelStory()?"~w~":"~g~")+text;if(styled==s.objective)return;ClearObjective(h);s.objective=styled;h.message(h.user,RE3_DM_MESSAGE,s.objective.c_str(),5000,1);}
void ReleaseFlag(const Host&h){if(s.ownFlag)h.mission_flag(h.user,0);s.ownFlag=false;}
void Restore(const Host&h){if(s.inventory)h.restore_inventory(h.user,s.inventory);s.inventory=0;}
bool Ped(const Host&h,const Target&t,Re3DarkelPed&out){return h.ped(h.user,&t.token,&out)!=0;}
bool Vehicle(const Host&h,size_t i,Re3DarkelCar&out){return i<s.cars.size() && h.car(h.user,&s.cars[i].token,&out);}
int Crowd(const Host&h){Re3DarkelCar car{};if(!Vehicle(h,0,car))return 0;int n=0;for(const auto&t:s.targets){Re3DarkelPed p{};if(Ped(h,t,p) && !(p.flags&RE3_DARKEL_DEAD) && Distance(p.position,car.position,true)<7)++n;}return n;}
bool Ground(const Host&h,Point&at,float radius){
 Point hit{};float normal=0,water=0;if(!h.surface(h.user,&at,6,6,&hit,&normal,&water) || normal<.8f || std::abs(hit.z-at.z)>4.f || water>hit.z)return false;
 Point candidate=hit;candidate.z+=1.f;Point clearance=hit;clearance.z+=std::max(1.f,radius+.15f);
 if(!h.sphere_clear(h.user,&clearance,radius,1))return false;at=candidate;return true;
}
bool GroundNear(const Host&h,Point&at,float radius,float drift){const auto centre=at;for(int n=0;n<121;++n){const float angle=float(n*137%360)*.01745329252f,offset=drift*std::sqrt(float(n)/120.f);auto candidate=Add(centre,{std::cos(angle)*offset,std::sin(angle)*offset,0});if(Ground(h,candidate,radius)){at=candidate;return true;}}return false;}
bool Road(const Host&h,Point&at,float radius){h.load_scene(h.user,&at);Point road{};if(!h.road(h.user,&at,512,&road) || Distance(road,at)>80)return false;h.load_scene(h.user,&road);if(!GroundNear(h,road,radius,8))return false;at=road;return true;}
bool Meeting(const Host&h){if(s.resolved)return true;auto at=meetingBase;if(!Ground(h,at,.5f))return false;s.meeting=at;s.resolved=true;ClearBlip(h,s.contact);return true;}
bool Load(const Host&h,uint32_t role){const int model=h.model(h.user,role);return model>=0 && h.load_model(h.user,model);}
bool Targets(const Host&h,int count,Point centre,bool crowd){
 Frame f{};if(!Read(&h,f) || f.free_peds<count+6 || s.targets.size()+size_t(count)>32)return false;
 for(int i=0;i<3;++i)if(!Load(h,RE3_DM_BUSINESSMAN1+i))return false;
 s.targets.reserve(s.targets.size()+size_t(count));
 for(int i=0;i<count;++i){bool found=false;Point at{};
  for(int trial=0;trial<120 && !found;++trial){const float angle=float((trial*37+i*137)%360)*.01745329252f,radius=crowd?8.f+float((trial+i)%3):8.f+float((trial*7+i*3)%19);at=Add(centre,{std::cos(angle)*radius,std::sin(angle)*radius,0});found=Ground(h,at,.45f);if(found && crowd){auto a=Add(at,{0,0,.5f}),b=Add(centre,{0,0,.5f});found=h.line_of_sight(h.user,&a,&b)!=0;}}
  if(!found)return false;Token token{};if(!h.spawn_ped(h.user,h.model(h.user,RE3_DM_BUSINESSMAN1+i%3),&at,crowd?&centre:nullptr,&token))return false;s.targets.push_back({token,false});
 }return true;
}
bool CarSpawn(const Host&h,uint32_t role,Point at,bool marked){
 Frame f{};if(!Read(&h,f) || f.free_cars<3 || (marked && f.free_blips<1) || s.cars.size()>=8 || !Load(h,role))return false;
 const bool tunnel = BetaDarkelStory() && role == RE3_DM_ICECREAM;
 if(!tunnel && !Road(h,at,.5f))return false;
 const Re3DarkelPlacement placement = tunnel
     ? Re3DarkelPlacement{2,3,1.25f,.8f,0,2,.6f,.35f,.85f,.4f}
     : Re3DarkelPlacement{6,6,4,.8f,12,121,.6f,.35f,.85f,.4f};Token token{};
 s.cars.reserve(s.cars.size()+1);if(!h.spawn_car(h.user,h.model(h.user,role),&at,&placement,&token))return false;
 Car car{token,-1,false};if(marked)car.blip=h.blip(h.user,&token,nullptr,0);s.cars.push_back(car);return !marked || car.blip>=0;
}
void Finish(const Host&h,bool passed,const char* reason){
 Frame f{};Read(&h,f);ClearObjective(h);BetaVanEnd();BetaEndShot();const int finished=s.job;s.job=-1;s.phase=0;
 if(finished==0)h.frenzy(h.user,0,0,0,nullptr,0);
 Restore(h);ReleaseFlag(h);ClearBlip(h,s.destinationBlip);
 for(const auto&t:s.targets)h.remove(h.user,&t.token);s.targets.clear();for(auto&car:s.cars){ClearBlip(h,car.blip);h.remove(h.user,&car.token);}s.cars.clear();ClearBlip(h,s.contact);
 s.cooldown=f.now+(passed?2500:10000);s.resultUntil=f.now+7000;
 if(passed && finished>=0){const bool first=!(s.completed&(1u<<finished));s.completed|=1u<<finished;if(first && h.reward)h.reward(h.user,finished);s.message=std::string(names[finished])+" passed - "+(first?rewards[finished]:"reward already collected");s.briefJob=Next();if(s.briefJob<0)s.message="Both Darkel jobs are complete.";h.sound(h.user,RE3_DM_SOUND_PASS);}
 else{s.message=reason?reason:"";h.sound(h.user,RE3_DM_SOUND_FAIL);}
 if(finished>=0){h.message(h.user,RE3_DM_RESULT,passed?"M_PASS":"M_FAIL",5000,0);if(!passed && reason && *reason)h.message(h.user,RE3_DM_MESSAGE,reason,5000,1);}
}
uint32_t Start(void*,const Host*h,int32_t selected){
 Frame f{};if(!Read(h,f))return 0;
 if(selected<0 || selected!=Next() || !Enabled() || !Available(f) || (f.player.flags&RE3_DARKEL_IN_VEHICLE) || f.wanted || Before(f.now,s.cooldown) || Distance(f.player.position,s.meeting)>12){s.message="Meet Darkel on foot, without a wanted level, outside a mission. Failed jobs have a ten-second retry delay.";return 0;}
 if(f.free_blips<8){s.message="There are not enough free radar slots for this job.";return 0;}
 s.job=selected;s.score=0;s.phase=1;s.detonated=false;s.lureStarted=s.holdTime=s.holdLast=0;bool ready=true;
 if(selected==0){
  s.destination = BetaDarkelStory() ? Point{900.77f,-690,14.783f} : Point{935,-690,16};
  ready=(BetaDarkelStory() || Road(*h,s.destination,.5f)) && Load(*h,RE3_DM_ROCKET);for(int i=0;ready && i<3;++i)ready=Load(*h,RE3_DM_BUSINESSMAN1+i);}
 else if(selected==1 && BetaDarkelStory()){
  s.destination={1219.6875f,-1137.1875f,11.82f};
  ready=false;
  for(float y : {-378.f,-387.f,-396.f}){
   if(CarSpawn(*h,RE3_DM_ICECREAM,{1320.22f,y,15.244f},true)){ready=true;break;}
   if(!s.cars.empty())break; // creation succeeded but the blip failed
  }
  if(!ready){Finish(*h,false,"There's no room for the van in the tunnel.");return 0;}
 }
 else if(selected==1){Point at{1381,-382,15};s.destination={1219.6875f,-1137.1875f,11.5625f};h->load_scene(h->user,&at);ready=CarSpawn(*h,RE3_DM_ICECREAM,at,true) && Road(*h,s.destination,1.5f);}
 else if(selected==2){s.destination={1045,-438,16};h->load_scene(h->user,&s.destination);ready=Road(*h,s.destination,.5f) && Load(*h,RE3_DM_GRENADE);for(int i=0;ready && i<6;++i)ready=CarSpawn(*h,RE3_DM_COMPACT,{1030.f+8+6*(i%3),-425.f-9-8*(i/3),16},true);}
 else if(selected==3){s.destination={1219.6875f,-1137.1875f,11.5625f};h->load_scene(h->user,&s.destination);ready=Road(*h,s.destination,1.f);}
 else{Point at{1381,-382,15};s.destination={1219.6875f,-1137.1875f,11.5625f};h->load_scene(h->user,&at);ready=CarSpawn(*h,RE3_DM_FBICAR,at,true) && Road(*h,s.destination,2.f);}
 if(ready && selected!=1){s.destinationBlip=h->blip(h->user,nullptr,&s.destination,0);ready=s.destinationBlip>=0;}
 if(!ready){Finish(*h,false,"This area is obstructed or its models/pools are unavailable. No job was started.");return 0;}
 s.inventory=h->take_inventory(h->user);if(!s.inventory || !h->mission_flag(h->user,1)){Finish(*h,false,"The campaign owns the mission or inventory state. No job was started.");return 0;}s.ownFlag=true;
 Read(h,f);s.started=f.now;if(selected==2){h->player_action(h->user,RE3_DM_GIVE_GRENADE,50,nullptr);h->sound(h->user,RE3_DM_SOUND_START);}
 ClearBlip(*h,s.contact);ClearObjective(*h);const char* title=names[selected];
 if(BetaDarkelStory() && selected==1)title="I SCREAM, YOU SCREAM";
 if(BetaDarkelStory() && selected==0)title="BAD BUSINESS";
 h->message(h->user,RE3_DM_BIG_MESSAGE,title,15000,1);s.message=names[selected];s.phase=(selected==0 || selected==2)?12:1;
 if(BetaDarkelStory()){
  Re3DarkelCar van{};
  if(selected==1 && Vehicle(*h,0,van))BetaStartShot(selected,van.position,f.now);
  if(selected==0)BetaStartShot(selected,f.player.position,f.now);
 }
 h->player_action(h->user,RE3_DM_CLOSE_TRAINER,0,nullptr);return 1;
}
void Interact(void*,const Host*h){
 Frame f{};if(!Read(h,f))return;
 if(s.job<0){if(s.briefJob<0 || !Available(f) || !s.resolved || (f.player.flags&RE3_DARKEL_IN_VEHICLE) || Distance(f.player.position,Marker(*h))>5)return;
  if(HasScene(*h,s.briefJob)){if(f.wanted || Before(f.now,s.cooldown))return;Point floor{};float normal=0,water=0;if(!h->surface(h->user,&s.meeting,2,6,&floor,&normal,&water)){s.message="Darkel's camera staging is obstructed. Return when the area is clear.";return;}
   if(!h->mission_flag(h->user,1))return;s.ownFlag=true;if(h->scene_start(h->user,s.briefJob,&floor)){ClearBlip(*h,s.contact);ClearObjective(*h);s.cutsceneJob=s.briefJob;s.phase=11;h->player_action(h->user,RE3_DM_CLOSE_TRAINER,0,nullptr);}else{ReleaseFlag(*h);s.message="Darkel's cutscene assets could not be loaded.";}return;
  }
  if(s.phase==10)Start(nullptr,h,s.briefJob);else{s.phase=10;s.message=briefings[s.briefJob];Objective(*h,s.message);}return;
 }
 Re3DarkelCar car{};if(s.job==1 && !BetaDarkelStory() && s.phase==3 && Crowd(*h)==4 && !(f.player.flags&RE3_DARKEL_IN_VEHICLE) && Vehicle(*h,0,car) && Distance(f.player.position,car.position,true)>=12){s.detonated=true;s.phase=4;h->blow_up(h->user,&car.token,&f.player.token);}
}
void Clear(void*,const Host*h){if(!Valid(h))return;ClearObjective(*h);if(h->scene_stop)h->scene_stop(h->user);if(s.job>=0)Finish(*h,false,"Darkel job cancelled before saving/loading.");ReleaseFlag(*h);ClearBlip(*h,s.contact);ClearBlip(*h,s.destinationBlip);s.phase=0;s.cutsceneJob=-1;}
void Cancel(void*,const Host*h){if(!Valid(h))return;if(Scene(*h)){h->scene_stop(h->user);ReleaseFlag(*h);}if(s.job>=0)Finish(*h,false,"Darkel job cancelled. Retry after ten seconds.");else s.phase=0;}
void Reset(void*,const Host*h){if(Valid(h))Clear(nullptr,h);s=State{};}
uint32_t Locate(void*,const Host*h){
 Frame f{};if(!Read(h,f))return 0;if(!Enabled() || !Available(f) || (f.player.flags&RE3_DARKEL_IN_VEHICLE)){s.message="Start on foot outside a mission in the GTA 2000 campaign.";return 0;}
 h->load_scene(h->user,&s.meeting);if(!Meeting(*h)){h->load_scene(h->user,&f.player.position);s.message="The meeting place is obstructed.";return 0;}
 auto at=Add(s.meeting,{0,HasScene(*h)?-5.5f:-3.f,0});if(!GroundNear(*h,at,.5f,5)){h->load_scene(h->user,&f.player.position);s.message="The meeting place is obstructed.";return 0;}
 h->player_action(h->user,RE3_DM_TELEPORT,0,&at);h->player_action(h->user,RE3_DM_CLOSE_TRAINER,0,nullptr);s.lastScan=0;s.message=HasScene(*h)?"Walk into the red marker to meet Darkel.":"Enter the red mission marker to hear the next job.";return 1;
}
std::string CurrentObjective(const Host&h,const Frame&f){
 if(s.phase==12)return "Head over to ~b~Chinatown~w~.";
 if(s.job==0)return "Kill twenty businessmen with the rocket launcher.";
 if(s.job==2)return "Destroy the six marked cars.";
 if(s.job==1){
  if(s.phase==1)return !s.cars.empty() && Same(f.vehicle,s.cars[0].token)?"Park the van in the ~b~yard at Atlantic Quays~w~.":"Get in the ~b~ice cream van~w~.";
  if(s.phase==2)return !s.cars.empty() && Same(f.vehicle,s.cars[0].token)?
      "Play the ice cream chimes.":"Get back in the van.";
  if(s.phase==3){if(Crowd(h)<4)return "Here come your customers.";if(f.player.flags&RE3_DARKEL_IN_VEHICLE)return "Get out of the van and stand well back.";Re3DarkelCar car{};if(Vehicle(h,0,car) && Distance(f.player.position,car.position,true)<12)return "Stand well back from the van.";return "Press E to detonate the van.";}return "Destroy the crowd with the van's explosion.";
 }
 if(s.job==3)return s.phase==1?"Go to the marked yard.":s.phase==2?"Keep the police in the yard.":"Lose the police.";
 return s.phase<=2?"Steal the marked FBI car and deliver it without the police.":"Steal the marked tank and deliver it without the police.";
}
void Update(void*,const Host*h){
 Frame f{};if(!Read(h,f))return;if(!Enabled() || !(f.flags&RE3_DM_SUPPORTED)){Clear(nullptr,h);return;}if(f.flags&(RE3_DM_PAUSED|RE3_DM_REPLAY))return;
 const auto now=f.now;const auto scene=Scene(*h);
 if(scene){if(!f.player.token.identity || (f.player.flags&RE3_DARKEL_DEAD) || !(f.flags&RE3_DM_PLAYING)){Clear(nullptr,h);return;}if(scene==2){h->scene_stop(h->user);ReleaseFlag(*h);s.phase=0;const auto job=s.cutsceneJob;s.cutsceneJob=-1;Start(nullptr,h,job);}return;}
 if(s.job>=0){
  if(BetaShotActive()){
   s.started=now;
   if(Controllable(f) && (f.flags&RE3_DM_PLAYING) && !(f.flags&RE3_DM_SCRIPT) && BetaHoldShot(now))return;
   BetaEndShot();
  }
  ClearBlip(*h,s.contact);
  if(s.job==1 && BetaDarkelStory()){
   if(s.cars.empty()){Finish(*h,false,"You wrecked the van!");return;}
   if(!f.player.token.identity || (f.player.flags&RE3_DARKEL_DEAD) || !(f.flags&RE3_DM_PLAYING) ||
      (f.flags&RE3_DM_SCRIPT)){Finish(*h,false,"You blew it!");return;}
   auto& van=s.cars[0];
   if(s.phase==1 && Same(f.vehicle,van.token)){
    ClearObjective(*h);
    ClearBlip(*h,van.blip);
    if(!BetaVanBegin()){Finish(*h,false,"The van job is unavailable.");return;}
    s.phase=5;
   }
   if(s.phase==5){
    const int result=BetaVanTick(now);
    if(result)Finish(*h,result>0,result>0?"":"You blew it!");
    return;
   }
   Re3DarkelCar current{};
   if(!Vehicle(*h,0,current) || (current.flags&RE3_DM_WRECKED)){
    Finish(*h,false,"You wrecked the van!");return;
   }
   Objective(*h,"Get in the ~b~ice cream van~w~.");
   return;
  }
  if(s.job==1 && !s.cars.empty()){
   auto& van=s.cars[0];
   Re3DarkelCar current{};
   if(s.phase==2 && Vehicle(*h,0,current) && Distance(current.position,s.destination)>=7){
    s.phase=1;
    s.lureStarted=0;
   }
   if(s.phase==1 && Same(f.vehicle,van.token)){
    ClearBlip(*h,van.blip);
    if(s.destinationBlip<0)s.destinationBlip=h->blip(h->user,nullptr,&s.destination,0);
   }else if(s.phase==1 || s.phase==2){
    ClearBlip(*h,s.destinationBlip);
    if(Same(f.vehicle,van.token))ClearBlip(*h,van.blip);
    else if(van.blip<0)van.blip=h->blip(h->user,&van.token,nullptr,0);
   }else ClearBlip(*h,van.blip);
  }
  Objective(*h,CurrentObjective(*h,f));
  if(!f.player.token.identity || (f.player.flags&RE3_DARKEL_DEAD) || !(f.flags&RE3_DM_PLAYING)){Finish(*h,false,"You blew it!");return;}
  if(f.flags&RE3_DM_SCRIPT){Finish(*h,false,"Darkel job stopped for a campaign mission.");return;}
  if(s.phase==12){if(now-s.started>=180000){Finish(*h,false,"You're too late!");return;}if(Distance(f.player.position,s.destination)>35)return;
   if(s.job==0){if(!Load(*h,RE3_DM_ROCKET) || !Targets(*h,24,s.destination,false)){Finish(*h,false,"The target area is obstructed. Return to retry.");return;}int32_t models[]={h->model(h->user,RE3_DM_BUSINESSMAN1),h->model(h->user,RE3_DM_BUSINESSMAN2),h->model(h->user,RE3_DM_BUSINESSMAN3)};h->frenzy(h->user,1,60000,20,models,3);}
   ClearBlip(*h,s.destinationBlip);s.phase=1;s.started=now;Read(h,f);
  }
  if(now-s.started>=limits[s.job]){Finish(*h,false,"You're out of time!");return;}
  if(s.job==0){if(f.frenzy_passed){Finish(*h,true,"");return;}if(!(f.flags&RE3_DM_FRENZY)){Finish(*h,false,"You blew it!");return;}}
  else if(s.job==2){if(s.score>=6){Finish(*h,true,"");return;}}
  else if(s.job==3){const bool inside=Distance(f.player.position,s.destination)<45;
   if(s.phase==1 && inside){h->player_action(h->user,RE3_DM_WANTED,3,nullptr);s.phase=2;s.holdLast=now;f.wanted=3;}
   if(s.phase==2){if(inside && f.wanted>=3 && s.holdLast)s.holdTime+=std::min(now-s.holdLast,uint32_t(1000));s.holdLast=now;if(s.holdTime>=120000){s.phase=3;ClearBlip(*h,s.destinationBlip);s.message="Lose the police. Keep away from Darkel's meeting place.";}}
   if(s.phase==3 && !f.wanted){Finish(*h,true,"");return;}
  }else if(s.job==4){const size_t index=s.phase<=2?0:1;Re3DarkelCar car{};
   if(!Vehicle(*h,index,car) || (car.flags&RE3_DM_WRECKED) || car.health<=0){Finish(*h,false,"Darkel's vehicle was destroyed. Return to retry.");return;}
   if((s.phase==1 || s.phase==3) && Same(f.vehicle,car.token)){h->player_action(h->user,RE3_DM_WANTED,s.phase==1?3:4,nullptr);f.wanted=s.phase==1?3:4;++s.phase;}
   if((s.phase==2 || s.phase==4) && Same(f.vehicle,car.token) && Distance(car.position,s.destination)<7 && car.speed<.05f && !f.wanted){ClearBlip(*h,s.cars[index].blip);s.score=int(index)+1;if(index==1){Finish(*h,true,"");return;}if(!CarSpawn(*h,RE3_DM_TANK,{1381,-382,15},true)){Finish(*h,false,"The tank could not be placed safely. Return to retry.");return;}s.phase=3;}
  }else if(s.job==1){Re3DarkelCar van{};
   if(!Vehicle(*h,0,van) || (!s.detonated && (van.flags&RE3_DM_WRECKED))){Finish(*h,false,"You wrecked the van!");return;}
   if(s.phase==1 && Same(f.vehicle,van.token) && Distance(van.position,s.destination)<6 && van.speed<.05f){s.phase=2;ClearBlip(*h,s.destinationBlip);}
   if(s.phase==2 && Same(f.vehicle,van.token) && Distance(van.position,s.destination)<7 && ((van.flags&RE3_DM_SIREN) || (f.flags&RE3_DM_HORN))){if(!s.lureStarted)s.lureStarted=now;if(now-s.lureStarted>=1500){if(!Targets(*h,4,van.position,true)){Finish(*h,false,"The crowd could not reach this spot. Retry in a clear area.");return;}s.phase=3;}}
   if(s.phase==3){int close=0;for(const auto&t:s.targets){Re3DarkelPed p{};if(!Ped(*h,t,p) || (p.flags&RE3_DARKEL_DEAD)){Finish(*h,false,"You lost your customers!");return;}if(Distance(p.position,van.position,true)<7)++close;}
    if((f.flags&RE3_DM_ACTION) && !(f.flags&RE3_DM_TRAINER)){if(close<4)s.message="Wait for all four adults to reach the van before detonating.";else Interact(nullptr,h);}}
   if(s.phase==4 && s.score>=4){Finish(*h,true,"");return;}
  }return;
 }
 if(!Available(f) || s.briefJob<0){ClearBlip(*h,s.contact);s.phase=0;return;}if(Before(now,s.cooldown))return;
 if(s.contact<0 && f.free_blips)s.contact=h->blip(h->user,nullptr,&s.meeting,1);
 const auto distance=Distance(f.player.position,s.meeting);if(distance<90 && !s.resolved && now-s.lastScan>1000){s.lastScan=now;Meeting(*h);}
 if(distance<90 && s.resolved){const auto marker=Marker(*h);const Re3DarkelMarker m{0xFA17DA01,marker,1.25f,210,25,25,160,1024,.12f};h->marker(h->user,&m);
  const bool inside=Distance(f.player.position,marker)<1.25f && std::abs(f.player.position.z-marker.z)<2;
  if(!inside)s.markerEntered=false;if(inside && !s.markerEntered && !(f.player.flags&RE3_DARKEL_IN_VEHICLE) && !f.wanted){s.markerEntered=true;Interact(nullptr,h);return;}}
 if(s.phase==10 && distance>8){s.phase=0;s.message="Briefing declined. Return to Darkel when ready.";}
 if(s.resolved && distance<5 && (f.flags&RE3_DM_ACTION) && !(f.flags&RE3_DM_TRAINER))Interact(nullptr,h);
}
void Killed(void*,const Token*victim,uint32_t explosion,uint32_t replay){if(!victim || replay || s.job!=1 || !s.detonated || !explosion)return;for(auto&t:s.targets)if(!t.credited && Same(t.token,*victim)){t.credited=true;++s.score;break;}}
void Destroyed(void*,const Token*vehicle,uint32_t player,uint32_t replay){if(!vehicle || replay || s.job!=2 || !player)return;for(auto&c:s.cars)if(!c.credited && Same(c.token,*vehicle)){c.credited=true;++s.score;break;}}
void Status(void*,const Host*h,Re3DarkelMissionStatus*out){if(!out || out->size<sizeof(*out))return;Frame f{};Read(h,f);*out={sizeof(*out),s.completed,uint32_t(s.job>=0 || (Valid(h) && Scene(*h))),uint32_t(s.resolved && s.contact>=0 && Available(f)),s.job,s.phase,s.score,s.briefJob,0,0,0,0,s.destination,Valid(h)?Marker(*h):s.meeting};
 if(s.job<0 || BetaShotActive() || (s.job==1 && BetaDarkelStory()) || (s.job==0 && s.phase!=12) || (f.flags&RE3_DM_REPLAY))return;const uint32_t elapsed=f.now-s.started,limit=s.phase==12?180000:limits[s.job];out->timer_active=1;out->seconds=elapsed>=limit?0:(limit-elapsed)/1000;out->counter_active=s.phase!=12 && (s.job==2 || (s.job==1 && s.phase==3) || (s.job==3 && s.phase==2));out->counter=s.job==1 && Valid(h)?Crowd(*h):s.job==3?int(s.holdTime/1000):s.score;
}
const char* Text(void*){return s.message.c_str();}
const char* JobName(void*,int32_t i){return i>=0 && i<5?names[i]:"Unknown job";}
int32_t FlowJob(void*,int32_t i){return i>=0 && i<2?order[i]:-1;}
void Checkpoint(void*,const Host*h,int32_t i){if(!Valid(h) || i<0 || i>=2)return;Reset(nullptr,h);for(int n=0;n<i;++n){const int job=order[n];s.completed|=1u<<job;if(h->reward)h->reward(h->user,job);}s.briefJob=Next();}
void LoadCompleted(void*,uint32_t mask){s.completed=mask & 3u;s.briefJob=Next();s.markerEntered=false;}
uint32_t CachePosition(void*,const Host*h,int32_t selected,Point*out){if(!Valid(h) || selected<0 || selected>=5 || !out)return 0;auto at=Add(routeBases[selected],{-4,-3,-1});Point hit{};float normal=0,water=0;if(h->surface(h->user,&at,6,1000,&hit,&normal,&water))at.z=hit.z;*out=at;return 1;}
uint32_t Travel(void*,const Host*h,int32_t selected){Frame f{};if(!Read(h,f) || !(s.completed&(1u<<4)) || selected<0 || selected>=5 || !Available(f) || (f.player.flags&RE3_DARKEL_IN_VEHICLE) || f.wanted)return 0;Point at{};if(!CachePosition(nullptr,h,selected,&at))return 0;at.z+=1;h->load_scene(h->user,&at);if(!GroundNear(*h,at,.5f,6))return 0;h->player_action(h->user,RE3_DM_TELEPORT,0,&at);s.message="You followed Darkel's cane route.";return 1;}
// Keep allocation failures inside the module and release every native lease.
void Emergency(const Host*h)noexcept{BetaVanEnd();BetaEndShot();if(Valid(h)){try{if(h->scene_stop)h->scene_stop(h->user);if(s.job==0)h->frenzy(h->user,0,0,0,nullptr,0);ClearObjective(*h);Restore(*h);ReleaseFlag(*h);ClearBlip(*h,s.contact);ClearBlip(*h,s.destinationBlip);for(const auto&t:s.targets)h->remove(h->user,&t.token);for(auto&c:s.cars){ClearBlip(*h,c.blip);h->remove(h->user,&c.token);}}catch(...){}}s.targets.clear();s.cars.clear();s.message.clear();s.objective.clear();s.job=-1;s.phase=0;s.cutsceneJob=-1;s.inventory=0;s.ownFlag=false;}
void SafeUpdate(void*u,const Host*h)noexcept{try{Update(u,h);}catch(...){Emergency(h);}}
uint32_t SafeStart(void*u,const Host*h,int32_t n)noexcept{try{return Start(u,h,n);}catch(...){Emergency(h);return 0;}}
void SafeInteract(void*u,const Host*h)noexcept{try{Interact(u,h);}catch(...){Emergency(h);}}
uint32_t SafeLocate(void*u,const Host*h)noexcept{try{return Locate(u,h);}catch(...){Emergency(h);return 0;}}
void SafeCancel(void*u,const Host*h)noexcept{try{Cancel(u,h);}catch(...){Emergency(h);}}
void SafeClear(void*u,const Host*h)noexcept{try{Clear(u,h);}catch(...){Emergency(h);}}
void SafeReset(void*u,const Host*h)noexcept{try{Reset(u,h);}catch(...){Emergency(h);s.completed=0;}}
void SafeCheckpoint(void*u,const Host*h,int32_t n)noexcept{try{Checkpoint(u,h,n);}catch(...){Emergency(h);}}
uint32_t SafeTravel(void*u,const Host*h,int32_t n)noexcept{try{return Travel(u,h,n);}catch(...){Emergency(h);return 0;}}
uint32_t ContactModel(void*,Re3DarkelPedModel*out){if(!out||out->size<sizeof(*out)||!Enabled())return 0;*out={sizeof(*out),89,"darkel","darkel","CIVMALE","STAT_TRAMP_MALE","shuffle",0};return 1;}
const Re3DarkelMissionService api{sizeof(api),1,nullptr,SafeUpdate,SafeStart,SafeInteract,SafeLocate,SafeCancel,SafeClear,SafeReset,Killed,Destroyed,Status,Text,JobName,FlowJob,SafeCheckpoint,LoadCompleted,CachePosition,SafeTravel,ContactModel};
}
void CampaignDarkelMissionStart(){s=State{};}
const Re3DarkelMissionService* CampaignDarkelMissionApi(){return &api;}
