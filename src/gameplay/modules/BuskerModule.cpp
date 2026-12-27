#include "BuskerModule.h"
#include "OptionalMod.h"
#include "CharacterMath.h"
#include "../source/BuskerMotion.h"
#include "../source/BuskerTiming.h"
#include <array>
#include <cstring>
#include <string>
#include <cctype>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
namespace {
using V=Re3CharacterVector;namespace M=gta2k::rig;
constexpr V anchor{84.05f,-724.3f,30.555f};
const V offsets[]={{.05f,2.1f,0},{-.1f,-.15f,0},{.55f,1.05f,0},{.35f,-1.95f,0}},audience{-9,0,0},markerOffset{-1.25f,0,0},arrival{-4.45f,0,-.663f};
V Add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}V Sub(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
float Distance(V a,V b){const auto d=Sub(a,b);return std::sqrt(d.x*d.x+d.y*d.y);}float Length(V a){return std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);}float Dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
struct Performer{V position{};uint32_t removedAt=0;bool owned=false,cooldown=false,interrupted=false;};
std::array<Performer,4> performers;std::filesystem::path root,settingsFile;
bool continuous=false;
bool enabled=true,attempted=false,ready=false,tipInside=false,tipActive=false,tipCharged=false;int tipSpeaker=-1;
uint32_t lastScan=0,tipStarted=0,lastTip=0;V tipPosition{};
Gta2kBuskerTiming::ApproachHint approach;Gta2kBuskerTiming::PlaybackClock performanceClock;float songGain=0;
template<size_t N>bool Copy(char(&to)[N],const std::string& from){if(from.size()>=N)return false;std::memcpy(to,from.c_str(),from.size()+1);return true;}
bool Valid(const Re3BuskerHost* h){return h&&h->size>=sizeof(*h)&&h->assets&&h->ground&&h->blocked&&h->spawn&&h->actor&&h->gesture&&h->charge&&h->help&&h->marker&&h->sound;}
void EndTip(const Re3BuskerHost* h){if(tipActive)h->gesture(h->user,0,0,-8,0);tipActive=tipCharged=false;tipSpeaker=-1;}
void Remove(const Re3BuskerHost* h,unsigned i,bool cooldown,uint32_t now){auto& p=performers[i];h->actor(h->user,i,RE3_BUSKER_REMOVE,nullptr);if(p.owned&&cooldown){p.cooldown=true;p.removedAt=now;}p.owned=p.interrupted=false;}
void Clear(void*,const Re3BuskerHost* h,uint32_t reset){if(!Valid(h))return;for(unsigned i=0;i<4;++i)Remove(h,i,false,0);EndTip(h);tipInside=false;approach.Reset();h->sound(h->user,reset?RE3_BUSKER_SOUND_RESET:RE3_BUSKER_SOUND_STOP,0,nullptr);if(reset){performers={};attempted=ready=false;lastScan=lastTip=0;performanceClock.Reset();songGain=0;}}
bool Stone(const Re3BuskerHost* h,V at,float normal,Re3BuskerGround& ground){
    return h->ground(h->user,&at,3,3,&ground)&&ground.found&&ground.normal_z>=normal&&std::abs(ground.z-at.z)<=.3f&&ground.model==2107&&ground.surface==0&&(!ground.water||ground.water_z<=ground.z);
}
bool Site(const Re3BuskerHost* h){Re3BuskerGround ground{};for(const auto& offset:offsets)if(!Stone(h,Add(anchor,offset),.95f,ground))return false;
    if(!Stone(h,Add(anchor,markerOffset),.95f,ground))return false;
    for(float side:{-1.5f,0.f,1.5f})if(!Stone(h,Add(Add(anchor,arrival),{0,side,0}),.8f,ground))return false;
    for(const auto& offset:offsets){const auto at=Add(Add(anchor,offset),{0,0,.85f});if(h->blocked(h->user,&at,.35f))return false;}return true;
}
bool Assets(const Re3BuskerHost* h){if(attempted && (ready || !continuous))return ready;attempted=true;std::array<Re3BuskerAsset,4> assets{};for(unsigned i=0;i<4;++i){const auto file=root/"modloader/valkyrie-buskers"/("gta2k-busker"+std::to_string(i+1));if(!Copy(assets[i].model,file.string()+".rwmodel")||!Copy(assets[i].texture,file.string()+".rwtexture"))return false;}ready=h->assets(h->user,assets.data(),4)!=0;return ready;}
bool Spawn(const Re3BuskerHost* h,unsigned i,Re3BuskerActor& actor){auto at=Add(anchor,offsets[i]);Re3BuskerGround ground{};if(!Stone(h,at,.95f,ground))return false;at.z=ground.z+(i==2?.32f:1.f);const auto facing=Sub(Add(anchor,audience),at);if(!h->spawn(h->user,i,&at,std::atan2(-facing.x,facing.y),8,.5f,&actor))return false;performers[i]={at,0,true,false,false};return true;}
void Tip(const Re3BuskerHost* h,const Re3BuskerFrame& f,int speaker){const float distance=Distance(f.player,tipPosition);const bool vehicle=(f.flags&RE3_BUSKER_IN_VEHICLE)!=0;const bool inMarker=distance<.5f&&std::abs(f.player.z-tipPosition.z)<2;
    if(distance>2.2f)tipInside=false;
    if(tipActive){if(vehicle||distance>1.7f||speaker<0||!(f.actors[tipSpeaker].flags&RE3_BUSKER_PRESENT)||performers[tipSpeaker].interrupted){EndTip(h);return;}
        if(!tipCharged&&f.now-tipStarted>=650){if(!h->charge(h->user,5)){EndTip(h);return;}tipCharged=true;lastTip=f.now;const auto voice=Add(f.actors[tipSpeaker].position,{0,0,.6f});h->sound(h->user,RE3_BUSKER_SOUND_THANKS,1,&voice);h->help(h->user,"Tipped the musicians $5.",1);}
        if(f.now-tipStarted>1800)EndTip(h);return;
    }
    if(speaker<0){approach.Reset();return;}const Re3BuskerMarker marker{0xFA17B005,tipPosition,.5f,0,57,140,120,1600,.08f};h->marker(h->user,&marker);
    if(approach.Show(distance,!vehicle))h->help(h->user,"Walk into the marker to tip the musicians $5.",0);
    if(!inMarker||tipInside||vehicle)return;tipInside=true;if(lastTip&&f.now-lastTip<2500)return;
    const auto facing=Sub(anchor,f.player);if((f.flags&RE3_BUSKER_STANDING)&&f.money>=5&&h->gesture(h->user,1,std::atan2(-facing.x,facing.y),8,1.15f)){tipActive=true;tipCharged=false;tipSpeaker=speaker;tipStarted=f.now;}
    else if(f.money<5)h->help(h->user,"You need $5 to tip the musicians.",1);
}
void Update(void*,const Re3BuskerFrame* input,const Re3BuskerHost* h) noexcept {try{
    if(!input||input->size<sizeof(*input)||!Valid(h))return;if(!enabled||!CampaignOptionalMod("valkyrie-buskers")||!(input->flags&RE3_BUSKER_AVAILABLE)){Clear(nullptr,h,0);return;}auto f=*input;
    const auto distance=Distance(f.player,anchor);
    for(unsigned i=0;i<4;++i){auto& p=performers[i];auto& actor=f.actors[i];if(p.owned&&!(actor.flags&RE3_BUSKER_PRESENT))Remove(h,i,!continuous,f.now);
        if(actor.flags&RE3_BUSKER_PRESENT){if(!(actor.flags&RE3_BUSKER_ALIVE)||actor.health<99||!(actor.flags&RE3_BUSKER_IDLE)||Distance(actor.position,anchor)>10){p.interrupted=true;h->actor(h->user,i,RE3_BUSKER_GRAVITY,nullptr);}if(!p.interrupted)h->actor(h->user,i,RE3_BUSKER_HOLD,&p.position);}
        if(distance>100 || (continuous && p.interrupted && distance>35)){Remove(h,i,false,f.now);actor.flags=0;}
    }
    if(distance<(continuous ? 100 : 75)&&f.now-lastScan>=(continuous ? 250u : 1000u)){lastScan=f.now;if(Site(h)&&Assets(h))for(unsigned i=0;i<4;++i)if(!performers[i].owned&&(!performers[i].cooldown||f.now-performers[i].removedAt>=300000))Spawn(h,i,f.actors[i]);}
    int speaker=-1;for(unsigned i:{3,0,1,2})if((f.actors[i].flags&RE3_BUSKER_PRESENT)&&!performers[i].interrupted){speaker=int(i);break;}
    if(speaker>=0){tipPosition=Add(anchor,markerOffset);tipPosition.z=performers[speaker].position.z-(speaker==2?.32f:1.f)+.15f;}
    const V sound=speaker>=0?V{anchor.x,anchor.y,tipPosition.z+1}:anchor;h->sound(h->user,RE3_BUSKER_SOUND_UPDATE,speaker>=0&&distance<50,&sound);Tip(h,f,speaker);
}catch(...){if(Valid(h))Clear(nullptr,h,0);}}
bool Same(const char* a,const char* b){for(unsigned i=0;i<32;++i){if(std::tolower(static_cast<unsigned char>(a[i]))!=b[i])return false;if(!b[i])return true;}return false;}
uint32_t Pose(void*,uint32_t actor,double now,const Re3BuskerJoint* joints,Re3CharacterMatrix* result,uint32_t count){
    namespace Motion=Gta2kBuskerMotion;if(actor>=4||!performers[actor].owned||performers[actor].interrupted||!joints||!result||count>512||!std::isfinite(now))return 0;
    const float sample=std::fmod(float(performanceClock.Seconds(now))/(60.f/118.f),Motion::BeatsPerLoop)*Motion::FrameCount/Motion::BeatsPerLoop;
    const unsigned a=unsigned(sample)%Motion::FrameCount,b=(a+1)%Motion::FrameCount;const float t=sample-std::floor(sample);
    for(unsigned i=0;i<count;++i){result[i]=joints[i].bind;for(unsigned j=0;j<Motion::JointCount;++j)if(Same(joints[i].name,Motion::Names[j])){
        const auto& x=Motion::Frames[a][actor][j];const auto& y=Motion::Frames[b][actor][j];const float sign=x.w*y.w+x.x*y.x+x.y*y.y+x.z*y.z<0?-1.f:1.f;
        Re3CharacterPose q{x.x+(sign*y.x-x.x)*t,x.y+(sign*y.y-x.y)*t,x.z+(sign*y.z-x.z)*t,x.w+(sign*y.w-x.w)*t,{0,0,0}};
        const float length=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);if(length<=0)return 0;q.x/=length;q.y/=length;q.z/=length;q.w/=length;
        result[i]=M::Mul(joints[i].bind,M::Rotation({q.x,q.y,q.z,q.w}));result[i].position=Add(joints[i].bind.position,{x.tx+(y.tx-x.tx)*t,x.ty+(y.ty-x.ty)*t,x.tz+(y.tz-x.tz)*t});break;
    }}return 1;
}
uint32_t Location(void*,uint32_t arrivalRequested,V* out){if(!out)return 0;*out=arrivalRequested?Add(anchor,arrival):anchor;return 1;}
uint32_t AudioAssets(void*,Re3BuskerAudioAssets* out){if(!out)return 0;Re3BuskerAudioAssets value{};Copy(value.song,"modloader/valkyrie-buskers/audio/busker-song.mp3");Copy(value.voice,"modloader/valkyrie-buskers/audio/busker-thanks.wav");value.loops=0;*out=value;return 1;}
float Gain(V source,V listener,float range){const auto fraction=std::clamp((Length(Sub(source,listener))-3)/(range-3),0.f,1.f);return 1-fraction*fraction*(3-2*fraction);}
uint32_t Mix(void*,const Re3BuskerAudioFrame* in,Re3BuskerAudioMix* out){if(!in||in->size<sizeof(*in)||!out||!std::isfinite(in->now))return 0;performanceClock.Update(in->now,in->audible!=0,in->duration);if(!in->audible){songGain=0;*out={};return 1;}
    const float target=.8f*Gain(in->origin,in->camera,45)*in->music/127.f;songGain+=std::clamp(in->step/30.f,0.f,1.f)*(target-songGain);
    const auto delta=Sub(in->origin,in->camera),voice=Sub(in->voice,in->camera);const auto distance=std::max(1.f,Length(delta)),vd=std::max(1.f,Length(voice));const float pan=Dot(delta,in->right)/distance,width=.22f*std::max(0.f,1-Length(delta)/30);
    *out={songGain*(in->voice_playing?.45f:1.f),Gain(in->voice,in->camera,24)*in->sfx/127.f,pan-width,pan+width,-Dot(delta,in->forward)/distance,Dot(voice,in->right)/vd,-Dot(voice,in->forward)/vd};return 1;
}
void StopAudio(void*,double now,uint32_t reset){if(reset)performanceClock.Reset();else if(std::isfinite(now))performanceClock.Update(now,false);songGain=0;}
uint32_t Enabled(void*){return enabled && CampaignOptionalMod("valkyrie-buskers");}
void Configure(void*,uint32_t value){
    if(!CampaignOptionalMod("valkyrie-buskers"))return;
    enabled=value!=0;
#ifdef _WIN32
    if(!settingsFile.empty())WritePrivateProfileStringW(L"Experimental",L"BuskerPerformances",enabled?L"1":L"0",settingsFile.c_str());
#endif
}
const Re3BuskerService api{sizeof(api),1,nullptr,Update,Clear,Pose,Location,AudioAssets,Mix,StopAudio,Enabled,Configure};
}
void CampaignBuskerStart(const std::filesystem::path& directory, bool sharedMod, bool beta){
    continuous = sharedMod && beta;
    root=directory;settingsFile=(sharedMod || root.empty()) ? std::filesystem::path{} : root/"gta-2k.ini";enabled=true;performers={};attempted=ready=tipInside=tipActive=tipCharged=false;tipSpeaker=-1;lastScan=lastTip=tipStarted=0;approach.Reset();performanceClock.Reset();songGain=0;
#ifdef _WIN32
    if (!sharedMod) {
        auto ini=settingsFile;
        if(!std::filesystem::exists(ini))ini=root/"modloader/valkyrie-resources/gta-2k.ini";
        enabled=GetPrivateProfileIntW(L"Experimental",L"BuskerPerformances",1,ini.c_str())!=0;
    }
#endif
}
const Re3BuskerService* CampaignBuskerApi(){return &api;}
