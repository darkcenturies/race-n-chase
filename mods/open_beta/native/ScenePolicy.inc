#include "DarkelSceneModule.h"
#include "CharacterMath.h"
#include "MenuImages.h"
#include <array>
#include <vector>
#include <fstream>
#include <string>
#include <cstring>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
namespace {
using namespace gta2k::rig;
using Host=Re3DarkelSceneHost;
constexpr float pi=3.14159265358979323846f;
std::filesystem::path root;
std::array<bool, 5> sceneAvailable{};
struct Line{uint32_t begin,end;std::u16string text;};std::vector<Line> lines;
bool active=false,playing=false;uint64_t nativeScene=0,voice=0,knock=0,cane=0;uint32_t durationMs=21000;float floorZ=0;int lastTime=-1;
std::string scene="dk01",selectedFile;Vector grip{},side{},forward{};
gta2k_menu::Texture portrait;Re3MenuHost portraitHost{};bool portraitAttempted=false,dialogueHeads=false;
void ReleasePortrait(){if(portrait.id && portraitHost.texture_close)portraitHost.texture_close(portraitHost.user,portrait.id);portrait={};portraitHost={};portraitAttempted=false;}
constexpr std::array<int,7> sceneStrikes[]={{{450,850,4500,9800,14300,19400,19800}},{{650,1800,5100,9400,13500,18300,19600}},{{800,1300,4900,8900,13100,18200,19500}},{{500,1600,4700,10300,14000,18700,19800}},{{700,1400,5800,9600,14800,18900,19900}}};
std::array<int,7> strikes=sceneStrikes[0];
int SceneNumber(int job){constexpr int numbers[]={3,1,2,4,5};return job>=0 && job<5?numbers[job]:0;}
bool Valid(const Host*h){return h && h->size>=sizeof(*h) && h->version==1 && h->frame && h->begin && h->end && h->sound_create && h->sound_close && h->sound_state && h->sound_command && h->model_open && h->model_close && h->text;}
bool Read(const Host*h,Re3DarkelSceneFrame&f){f={};f.size=sizeof(f);return Valid(h) && h->frame(h->user,&f);}
bool ProbeSceneAssets(int32_t job)try{
 const int n=SceneNumber(job);if(!n)return 0;char name[5];std::snprintf(name,sizeof(name),"dk%02d",n);std::error_code ec;
 for(const auto*ext:{".ifp",".dat",".wav",".lines"})if(!std::filesystem::is_regular_file(root/(std::string(name)+ext),ec))return 0;
 for(const auto*file:{"gun_cane.dff","gun_cane.txd"})if(!std::filesystem::is_regular_file(root/file,ec))return 0;return 1;
}catch(...){return false;}
uint32_t Available(void*, int32_t job)
{
 const int sceneNumber=SceneNumber(job);
 return sceneNumber && sceneAvailable[sceneNumber-1];
}
uint16_t U16(const uint8_t*p){return uint16_t(p[0])|(uint16_t(p[1])<<8);}uint32_t U32(const uint8_t*p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
bool LoadVoice(const Host&h){
 std::ifstream in(root/(scene+".wav"),std::ios::binary);std::array<uint8_t,12> header{};if(!in.read(reinterpret_cast<char*>(header.data()),header.size()) || std::memcmp(header.data(),"RIFF",4) || std::memcmp(header.data()+8,"WAVE",4))return false;
 const auto riff=U32(header.data()+4);if(riff<4 || riff>4*1024*1024)return false;uint32_t remaining=riff-4,rate=0;uint16_t format=0,channels=0,bits=0;std::vector<uint8_t> data;
 while(remaining){if(remaining<8)return false;std::array<uint8_t,8> tag{};if(!in.read(reinterpret_cast<char*>(tag.data()),8))return false;remaining-=8;const auto size=U32(tag.data()+4);if(size>remaining || size>4*1024*1024 || (size&1u)>remaining-size)return false;std::vector<uint8_t> chunk(size);if(size && !in.read(reinterpret_cast<char*>(chunk.data()),size))return false;remaining-=size;if(size&1){if(!in.ignore(1))return false;--remaining;}
  if(!std::memcmp(tag.data(),"fmt ",4)){if(size<16)return false;format=U16(chunk.data());channels=U16(chunk.data()+2);rate=U32(chunk.data()+4);bits=U16(chunk.data()+14);}else if(!std::memcmp(tag.data(),"data",4))data=std::move(chunk);
 }
 if(format!=1 || channels!=1 || bits!=16 || rate<8000 || rate>48000 || data.size()%2 || data.size()<size_t(rate)*20 || data.size()>size_t(rate)*120)return false;
 std::vector<int16_t> pcm(data.size()/2);for(size_t i=0;i<pcm.size();++i)pcm[i]=int16_t(U16(data.data()+i*2));durationMs=uint32_t(pcm.size()*1000/rate);voice=h.sound_create(h.user,pcm.data(),uint32_t(pcm.size()),rate);return voice!=0;
}
bool LoadLines(){
 std::ifstream in(root/(scene+".lines"));if(!in)return false;std::string row;lines.clear();while(std::getline(in,row)){if(!row.empty() && row.back()=='\r')row.pop_back();const auto first=row.find('|'),second=first==std::string::npos?first:row.find('|',first+1);if(first==std::string::npos || second==std::string::npos || second+1==row.size() || row.size()>240 || lines.size()>=32)return false;
  auto number=[](const std::string&s,uint32_t&n){if(s.empty() || s.size()>10)return false;uint64_t value=0;for(char c:s){if(c<'0'||c>'9')return false;value=value*10+unsigned(c-'0');if(value>UINT32_MAX)return false;}n=uint32_t(value);return true;};
  Line line{};if(!number(row.substr(0,first),line.begin) || !number(row.substr(first+1,second-first-1),line.end) || line.begin>=line.end || line.end>durationMs || (!lines.empty() && line.begin<lines.back().end))return false;
  for(unsigned char c:row.substr(second+1)){if(c<32 || c>126)return false;line.text.push_back(char16_t(c));}lines.push_back(std::move(line));
 }return !in.bad() && lines.size()>=3;
}
void Stop(void*,const Host*h){ReleasePortrait();if(Valid(h)){if(nativeScene)h->end(h->user,nativeScene);if(voice)h->sound_close(h->user,voice);if(knock)h->sound_close(h->user,knock);if(cane)h->model_close(h->user,cane);}nativeScene=voice=knock=cane=0;active=playing=false;lines.clear();lastTime=-1;}
uint32_t Start(void*,const Host*h,int32_t job,const Re3DarkelPoint*floor)try{
 Re3DarkelSceneFrame f{};if(!floor || !std::isfinite(floor->x) || !std::isfinite(floor->y) || !std::isfinite(floor->z) || active || !Read(h,f) || (f.flags&(RE3_DS_LOADED|RE3_DS_PROCESSING)))return 0;
 const int sceneNumber=SceneNumber(job);
 if(!sceneNumber || !(sceneAvailable[sceneNumber-1]=ProbeSceneAssets(job)))return 0;
 char name[5];std::snprintf(name,sizeof(name),"dk%02d",sceneNumber);scene=name;
 if(!LoadVoice(*h) || !LoadLines()){Stop(nullptr,h);return 0;}
 const auto dff=(root/"gun_cane.dff").u8string(),txd=(root/"gun_cane.txd").u8string();cane=h->model_open(h->user,dff.c_str(),txd.c_str());if(!cane){Stop(nullptr,h);return 0;}
 constexpr int rate=24000,count=12960;std::array<int16_t,count> pcm{};uint32_t noise=0x74a12731;
 for(int i=0;i<4800;++i){const float t=float(i)/rate;noise=noise*1664525u+1013904223u;const float n=float(int(noise>>16)-32768)/32768.f;const float sample=.45f*std::exp(-t*85)*n+.22f*std::exp(-t*36)*std::sin(2*pi*730*t)+.16f*std::exp(-t*52)*std::sin(2*pi*1370*t)+.1f*std::exp(-t*65)*std::sin(2*pi*2190*t);pcm[i]=int16_t(sample*26000);}
    for (int i = count - 1; i >= 0; --i) {
        auto bounce = [&](int ms) {
            const int j = i - 24 * ms;
            if (j < 1 || j >= 4799) return 0.f;
            return (pcm[j-1] + pcm[j] * 2 + pcm[j+1]) * .25f;
        };
        pcm[i] = int16_t(std::clamp(pcm[i] + .31f * bounce(86) + .21f * bounce(157)
                                  + .13f * bounce(243) + .08f * bounce(338), -32767.f, 32767.f));
    }
    knock=h->sound_create(h->user,pcm.data(),count,rate);
 strikes=sceneStrikes[sceneNumber-1];for(auto&strike:strikes)strike=int(double(strike)*durationMs/21000);floorZ=floor->z;lastTime=-1;grip={};active=true;
 const Re3DarkelSceneRequest request{sizeof(request),scene.c_str(),89,"darkel","darkel","player",*floor};nativeScene=h->begin(h->user,&request);if(!nativeScene){Stop(nullptr,h);return 0;}return 1;
}catch(...){Stop(nullptr,h);return 0;}
uint32_t Active(void*){return active?1u:0u;}
uint32_t State(void*,const Host*h){Re3DarkelSceneFrame f{};if(!active || !Read(h,f))return 0;return (f.flags&RE3_DS_RUNNING) && (f.flags&RE3_DS_FINISHED) && f.time+20>=durationMs?2u:1u;}
uint32_t Duration(void*){return durationMs;}
const char* File(void*,const char*requested)try{if(!active || !requested)return nullptr;std::string name(requested);if(name.size()>12)return nullptr;for(auto&c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');if(name!=scene+".ifp" && name!=scene+".dat")return nullptr;selectedFile=(root/name).u8string();return selectedFile.c_str();}catch(...){return nullptr;}
void Audio(void*,const Host*h){Re3DarkelSceneFrame f{};if(!active || !Read(h,f) || !(f.flags&RE3_DS_RUNNING))return;const bool paused=f.flags&(RE3_DS_PAUSED|RE3_DS_MENU);
 if(voice){if(paused){if(playing)h->sound_command(h->user,voice,RE3_DS_PAUSE,0,0,0);playing=false;}else{Re3DarkelSoundState state{};state.size=sizeof(state);h->sound_state(h->user,voice,&state);const float seconds=f.time*.001f;if(f.time<durationMs && (!playing || std::abs(state.seconds-seconds)>.15f))h->sound_command(h->user,voice,RE3_DS_SEEK,seconds,0,0);h->sound_command(h->user,voice,RE3_DS_GAIN,std::clamp(f.gain,0.f,1.f),0,0);if(!playing && f.time<durationMs){h->sound_command(h->user,voice,RE3_DS_PLAY,0,0,0);playing=true;}}}
 if(knock){if(paused){h->sound_command(h->user,knock,RE3_DS_PAUSE,0,0,0);return;}Re3DarkelSoundState state{};state.size=sizeof(state);if(h->sound_state(h->user,knock,&state) && state.paused)h->sound_command(h->user,knock,RE3_DS_PLAY,0,0,0);
  for(int strike:strikes)if(lastTime<strike && int(f.time)>=strike && int(f.time)-strike<100 && std::abs(grip.z-1-floorZ)<.015f){const auto delta=grip-f.camera;const float distance=std::max(1.f,extended::Length(Array(delta))),gain=.9f*std::min(1.f,4.f/distance)*std::clamp(f.gain,0.f,1.f);h->sound_command(h->user,knock,RE3_DS_POSITION,extended::Dot(Array(delta),Array(f.right))/distance,0,-extended::Dot(Array(delta),Array(f.forward))/distance);h->sound_command(h->user,knock,RE3_DS_GAIN,gain,0,0);h->sound_command(h->user,knock,RE3_DS_REWIND,0,0,0);h->sound_command(h->user,knock,RE3_DS_PLAY,0,0,0);}lastTime=int(f.time);
 }
}
void Draw(void*,const Host*h){
 Re3DarkelSceneFrame f{};if(!active || !Read(h,f) || !(f.flags&RE3_DS_RUNNING) || !(f.flags&RE3_DS_SUBTITLES) || (f.flags&(RE3_DS_PAUSED|RE3_DS_MENU)) || f.width<=0 || f.height<=0)return;
 for(const auto&line:lines)if(f.time>=line.begin && f.time<line.end){
  const auto* c=h->canvas;
  if(dialogueHeads && c && c->image_open && c->image_read && c->image_close && c->texture_create && c->texture_draw && c->texture_close){
   if(portraitHost.user!=c->user || portraitHost.texture_create!=c->texture_create)ReleasePortrait();
   if(!portraitAttempted){portraitAttempted=true;portraitHost=*c;portrait=gta2k_menu::Upload(*c,gta2k_menu::Read(*c,"modloader/valkyrie-darkel-missions/models/dialogue-heads.txd","darkel"));}
  }
  const float scale=std::min(f.width/640.f,f.height/480.f),left=(f.width-640*scale)*.5f+18*scale,y=f.height-96*scale;
  if(portrait.id){const Re3MenuQuad q{left,y,left+64*scale,y+64*scale,0,0,1,1,{255,255,255,255}};portraitHost.texture_draw(portraitHost.user,portrait.id,&q);}
  const Re3MenuText text{sizeof(text),reinterpret_cast<const uint16_t*>(line.text.c_str()),portrait.id?left+70*scale:f.width*.5f,portrait.id?y+5*scale:f.height-f.height/448.f*65,portrait.id?f.width-left-82*scale:f.width-f.width/640.f*100,f.width/640.f*.45f,f.height/448.f*.85f,portrait.id?0u:1u,portrait.id?Re3MenuColour{255,255,0,255}:Re3MenuColour{240,240,240,255}};
  h->text(h->user,&text,2,{0,0,0,255});break;
 }
}
uint32_t Head(void*,const Re3DarkelHeadFrame*f,Matrix*out){
 if(!active || !f || f->size<sizeof(*f) || !out || !Finite(f->head))return 0;auto across=Array(f->right_shoulder-f->left_shoulder);across[2]=0;if(extended::Length(across)<.03162277f || !extended::Unit(across))return 0;const auto body=extended::Cross({0,0,1},across);auto delta=f->target-f->head.position;const float distance=std::hypot(delta.x,delta.y);if(!std::isfinite(distance) || distance<.5f)return 0;
 const float yaw=std::atan2(body[1],body[0]),target=std::atan2(delta.y,delta.x),turn=std::clamp(std::remainder(target-yaw,2*pi),-pi/3,pi/3),pitch=std::clamp(std::atan2(delta.z,distance),-.20f,.20f),nod=.018f*std::sin(f->time*.002f);
 Vector direction{std::cos(yaw+turn)*std::cos(pitch+nod),std::sin(yaw+turn)*std::cos(pitch+nod),std::sin(pitch+nod)};auto horizontal=extended::Cross(Array(direction),{0,0,1});if(!extended::Unit(horizontal))return 0;const auto up=extended::Cross(horizontal,Array(direction));*out=f->head;out->right=Point(up);out->up=direction;out->at=Point(extended::Cross(up,Array(direction)));return Finite(*out)?1u:0u;
}
float Lift(uint32_t ms){for(int strike:strikes)if(int(ms)>=strike-280 && int(ms)<strike){const float phase=float(int(ms)-(strike-280))/280;return .065f*std::sin(phase*pi);}return 0;}
Matrix Turn(const Matrix&old,extended::GripVector from,extended::GripVector to,extended::GripVector pivot){auto result=Mul(old,Rotation(extended::GripTurn(from,to)));result.position=Point(pivot);return result;}
uint32_t Arm(void*,const Re3DarkelArmFrame*f,Re3DarkelArmResult*out){
 if(!active || !cane || !f || f->size<sizeof(*f) || !out || out->size<sizeof(*out))return 0;for(const auto&m:f->arm)if(!Finite(m))return 0;
 auto sideArray=Array(f->arm[0].position-f->left_shoulder);sideArray[2]=0;if(extended::Length(sideArray)<.03162277f || !extended::Unit(sideArray))return 0;side=Point(sideArray);forward=Point(extended::Cross({0,0,1},sideArray));
 auto target=f->arm[0].position+side*.10f+forward*.22f;target.z=floorZ+1+Lift(f->time);const auto shoulder=Array(f->arm[0].position),elbow=Array(f->arm[1].position),wrist=Array(f->arm[2].position);
 const auto relative=Mul(f->arm[2],Inverse(f->arm[1]));if(!Finite(relative))return 0;auto centre=Transform(f->arm[2],f->palm_local),offset=centre-f->arm[2].position;Matrix adjusted[3];
 for(int iteration=0;iteration<8;++iteration){extended::GripVector bent,reached;const auto wristTarget=target-offset;if(!extended::GripElbow(shoulder,elbow,wrist,Array(wristTarget),bent,reached))return 0;auto axis=extended::Sub(reached,shoulder);if(!extended::Unit(axis))return 0;const float along=extended::Dot(extended::Sub(bent,shoulder),axis),radius=extended::Length(extended::Sub(extended::Sub(bent,shoulder),extended::Scale(axis,along)));extended::GripVector pole={side.x*.25f-forward.x*.05f,side.y*.25f-forward.y*.05f,-1};pole=extended::Sub(pole,extended::Scale(axis,extended::Dot(pole,axis)));if(extended::Unit(pole))bent=extended::Add(shoulder,extended::Add(extended::Scale(axis,along),extended::Scale(pole,radius)));
  adjusted[0]=Turn(f->arm[0],extended::Sub(elbow,shoulder),extended::Sub(bent,shoulder),shoulder);adjusted[1]=Turn(f->arm[1],extended::Sub(wrist,elbow),extended::Sub(reached,bent),bent);adjusted[2]=Mul(relative,adjusted[1]);adjusted[2].position=Point(reached);centre=Transform(adjusted[2],f->palm_local);offset=centre-adjusted[2].position;
 }
 constexpr float scale=1.f/(.972042263f+.19f);grip=centre;*out={};out->size=sizeof(*out);for(int i=0;i<3;++i)out->arm[i]=adjusted[i];out->model=cane;out->cane={{side.x*scale,side.y*scale,0},{-forward.x*scale,-forward.y*scale,0},{0,0,-scale},{}};out->cane.position={grip.x-.125f*out->cane.right.x+.005f*out->cane.up.x,grip.y-.125f*out->cane.right.y+.005f*out->cane.up.y,grip.z-.19f*scale};return Finite(out->cane)?1u:0u;
}
const Re3DarkelSceneService api{sizeof(api),1,nullptr,Available,Start,Active,State,Duration,File,Stop,Audio,Draw,Head,Arm};
}
void CampaignDarkelSceneStart(const std::filesystem::path&directory){ReleasePortrait();root=directory/"anim/beta-darkel";
 for(int job=0;job<int(sceneAvailable.size());++job)sceneAvailable[SceneNumber(job)-1]=ProbeSceneAssets(job);
 active=playing=false;nativeScene=voice=knock=cane=0;durationMs=21000;lastTime=-1;lines.clear();scene="dk01";selectedFile.clear();}
const Re3DarkelSceneService* CampaignDarkelSceneApi(){return &api;}
