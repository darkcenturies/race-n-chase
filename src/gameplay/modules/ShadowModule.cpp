#include "ShadowModule.h"
#include "../source/ShadowCaptureBounds.h"
#include "../source/DistanceLogic.h"
#include <array>
#include <vector>
#include <string>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
namespace {
struct Slot {uint64_t entity=0,geometry=0,texture=0;int32_t model=-1;uint32_t refreshed=0,seen_frame=0;float radius=4;bool fresh=false;};
constexpr int32_t DefaultMode=1;
Slot slots[12];uint32_t budgetFrame=~0u,frameBuilds=0,budget=1024;int32_t mode=DefaultMode;std::filesystem::path ini;
struct Point {float x,y;};
struct Capture {Re3ShadowPoint origin,sun;float radius,ground;int resolution=128;std::vector<uint8_t> coverage;std::vector<Point> points;int triangles=0,left=512,right=-1,top=512,bottom=-1;};
void Triangle(Capture& c,Point a,Point b,Point d){
    const int resolution=c.resolution;
    if(!std::isfinite(a.x+a.y+b.x+b.y+d.x+d.y))return;
    const int first=std::clamp(int(std::floor(std::clamp((std::min)({a.y,b.y,d.y}),-1.f,float(resolution)))),0,resolution-1);
    const int last=std::clamp(int(std::ceil(std::clamp((std::max)({a.y,b.y,d.y}),-1.f,float(resolution)))),0,resolution-1);
    const Point p[]={a,b,d,a};
    for(int y=first;y<=last;++y){
        float left=1e9f,right=-1e9f;const float scan=y+.5f;
        for(int i=0;i<3;++i){
            if((p[i].y<=scan && p[i+1].y>scan)||(p[i+1].y<=scan && p[i].y>scan)){
                const float x=p[i].x+(scan-p[i].y)*(p[i+1].x-p[i].x)/(p[i+1].y-p[i].y);
                left=(std::min)(left,x);right=(std::max)(right,x);
            }
        }
        if(right<left)continue;
        const int l=std::clamp(int(std::ceil(std::clamp(left-.5f,-1.f,float(resolution)))),0,resolution);
        const int r=std::clamp(int(std::floor(std::clamp(right-.5f,-1.f,float(resolution))))+1,0,resolution);
        if(r>l){c.left=(std::min)(c.left,l);c.right=(std::max)(c.right,r-1);c.top=(std::min)(c.top,y);c.bottom=(std::max)(c.bottom,y);}
        for(int x=l;x<r;++x)c.coverage[y*resolution+x]=255;
    }
}
void Mesh(void* user,const Re3ShadowMesh* mesh){
 if(!mesh || mesh->size<sizeof(*mesh) || !mesh->points || !mesh->triangles || mesh->point_count>50000 || mesh->triangle_count>40000)return;
 auto& c=*static_cast<Capture*>(user);c.points.resize(mesh->point_count);
 for(uint32_t i=0;i<mesh->point_count;++i){const auto& world=mesh->points[i];const float z=(std::max)(0.f,world.z-c.ground),factor=c.resolution/(2*c.radius);c.points[i]={(world.x-c.origin.x-c.sun.x*z/c.sun.z+c.radius)*factor,(c.radius-(world.y-c.origin.y-c.sun.y*z/c.sun.z))*factor};}
 for(uint32_t i=0;i<mesh->triangle_count;++i){const auto& t=mesh->triangles[i];if(t.a>=c.points.size() || t.b>=c.points.size() || t.c>=c.points.size())continue;Triangle(c,c.points[t.a],c.points[t.b],c.points[t.c]);++c.triangles;}
}
bool Refresh(Slot& slot,const Re3ShadowHost* host,const Re3ShadowFacts& facts){
 try{
  Capture c;c.origin=facts.position;c.radius=facts.pedestrian?4.f:8.f;c.resolution=facts.player?512:128;const int resolution=c.resolution;
  c.coverage.resize(size_t(resolution)*resolution);c.ground=c.origin.z+facts.minimum.z;c.sun=facts.sun;c.sun.z=(std::max)(.3f,std::abs(c.sun.z));
  if(facts.pedestrian){const float x=(std::max)(std::abs(facts.minimum.x),std::abs(facts.maximum.x)),y=(std::max)(std::abs(facts.minimum.y),std::abs(facts.maximum.y));const float extent=(std::max)(.75f,std::sqrt(x*x+y*y));const float height=(std::max)(2.5f,facts.maximum.z-facts.minimum.z);c.radius=gta2k::ShadowCaptureRadius(c.radius,extent,height,c.sun.x,c.sun.y,c.sun.z);}
  if(!host->geometry(host->user,facts.entity,facts.geometry,Mesh,&c) || !c.triangles || std::none_of(c.coverage.begin(),c.coverage.end(),[](uint8_t v){return v!=0;}))return false;
  std::vector<uint8_t> pixels(size_t(resolution)*resolution*4);
  for(int y=(std::max)(0,c.top-1);y<=(std::min)(resolution-1,c.bottom+1);++y)for(int x=(std::max)(0,c.left-1);x<=(std::min)(resolution-1,c.right+1);++x){int alpha=0;for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){const int xx=x+dx,yy=y+dy;if(xx>=0 && yy>=0 && xx<resolution && yy<resolution)alpha+=c.coverage[yy*resolution+xx]*(dx==0?2:1)*(dy==0?2:1);}pixels[(size_t(y)*resolution+x)*4+3]=uint8_t(alpha/16);}
  const auto texture=host->texture_upload(host->user,slot.texture,pixels.data(),resolution,resolution*4);if(!texture)return false;slot.texture=texture;slot.radius=c.radius;slot.refreshed=facts.now;slot.fresh=true;return true;
 }catch(...){return false;}
}
bool Finite(Re3ShadowPoint p){return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);}
uint32_t Store(void*,const Re3ShadowHost* host,const Re3ShadowFacts* facts){
 if(!host || host->size<sizeof(*host) || host->version!=1 || !host->geometry || !host->texture_upload || !host->store || !host->distance || !facts || facts->size<sizeof(*facts) || !facts->entity || !facts->geometry || !facts->visible || !facts->strength || mode==1)return 0;
 if(!Finite(facts->position) || !Finite(facts->camera) || !Finite(facts->minimum) || !Finite(facts->maximum) || !Finite(facts->sun))return 0;
 const float x=facts->position.x-facts->camera.x,y=facts->position.y-facts->camera.y,z=facts->position.z-facts->camera.z;
 const float fade=gta2k::ShadowFade(std::sqrt(x*x+y*y+z*z),host->distance(host->user,facts->pedestrian?20.f:32.f));if(fade<=0)return 0;
 if(budgetFrame!=facts->frame){budgetFrame=facts->frame;frameBuilds=0;}
 Slot* selected=nullptr;
 auto identity=[&](const Slot& s){return s.entity==facts->entity && s.geometry==facts->geometry && s.model==facts->model;};
 auto assign=[&](Slot& s){s.entity=facts->entity;s.geometry=facts->geometry;s.model=facts->model;s.fresh=false;};
 if(facts->player){selected=&slots[0];if(!identity(*selected))assign(*selected);}
 for(unsigned i=1;!selected && i<std::size(slots);++i)if(identity(slots[i]))selected=&slots[i];
 for(unsigned i=1;!selected && i<std::size(slots);++i)if(!slots[i].entity || facts->frame-slots[i].seen_frame>2){selected=&slots[i];assign(*selected);}
 if(!selected)return 0;
 if((!selected->fresh || facts->now-selected->refreshed>=33) && (frameBuilds<2 || facts->player)){++frameBuilds;if(!Refresh(*selected,host,*facts))return 0;}
 else if(!selected->fresh)return 0;
 selected->seen_frame=facts->frame;const int strength=int(facts->strength*(mode==2?.65f:1.f)*fade);
 const Re3ShadowDraw request{sizeof(request),facts->player,uint32_t((std::max)(0,strength)),selected->texture,facts->position,selected->radius,6};return host->store(host->user,&request)?1u:0u;
}
void Release(void*,const Re3ShadowHost* host){for(auto& slot:slots){if(slot.texture && host && host->size>=sizeof(*host) && host->texture_close)host->texture_close(host->user,slot.texture);slot={};}budgetFrame=~0u;frameBuilds=0;}
uint32_t Limit(void*,uint32_t capacity,uint32_t player){const auto limit=(std::min)(capacity,budget);return player?limit:limit>2?limit-2:0;}
int32_t Mode(void*){return mode;}
uint32_t Budget(void*){return budget;}
// A standalone collection host owns its re3.ini and leaves the campaign path empty.
uint32_t SetMode(void*,int32_t selected){if(selected<0 || selected>2)return 0;
#ifdef _WIN32
 const auto text=std::to_wstring(selected);if(!ini.empty() && !WritePrivateProfileStringW(L"Graphics",L"Shadows",text.c_str(),ini.c_str()))return 0;
#endif
 mode=selected;return 1;}
uint32_t Quantize(float value){if(!std::isfinite(value))value=128;return uint32_t(std::clamp(std::floor(value/64+.5f)*64,64.f,1024.f));}
uint32_t SetBudget(void*,float selected){const auto next=Quantize(selected);
#ifdef _WIN32
 const auto text=std::to_wstring(next);if(!ini.empty() && !WritePrivateProfileStringW(L"Graphics",L"ShadowBudget",text.c_str(),ini.c_str()))return 0;
#endif
 budget=next;return 1;}
const Re3ShadowService service{sizeof(service),1,nullptr,Store,Release,Limit,Mode,Budget,SetMode,SetBudget};
}
void CampaignShadowStart(const std::filesystem::path& root){
 ini=root/"gta-2k.ini";if(!std::filesystem::exists(ini) && std::filesystem::exists(root/"modloader/valkyrie-resources/gta-2k.ini"))ini=root/"modloader/valkyrie-resources/gta-2k.ini";
 mode=DefaultMode;budget=1024;budgetFrame=~0u;frameBuilds=0;
#ifdef _WIN32
 mode=int(std::clamp(GetPrivateProfileIntW(L"Graphics",L"Shadows",DefaultMode,ini.c_str()),0u,2u));budget=Quantize(float(int(GetPrivateProfileIntW(L"Graphics",L"ShadowBudget",1024,ini.c_str()))));
#endif
}
const Re3ShadowService* CampaignShadowApi(){return &service;}
