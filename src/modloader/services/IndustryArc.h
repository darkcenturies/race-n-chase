#pragma once
#include "IndustryService.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>
namespace gta2k {
// Shared by drawing and contact damage: the visible polyline is the hazard.
constexpr float IndustryArcRange=360.f;
constexpr float IndustryArcHalo=.95f, IndustryArcCore=.11f;
constexpr float IndustryArcContactRadius=.90f;
constexpr float IndustryStrikeRadius=4.75f;
constexpr uint32_t IndustryArcPeriod=2700;
constexpr uint32_t IndustryStrikeCandidates=62;
constexpr float IndustryArcMaxPhaseSpan=18.f, IndustryArcMaxGroundSpan=48.f;
constexpr uint32_t IndustryArcShockCooldown=1000;
inline uint32_t ArcHash(uint32_t n){n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
inline float IndustryArcFlash(uint32_t now,uint32_t phase){
 const auto t=uint32_t(now+phase)%IndustryArcPeriod;
 if(t>=660u|| (t>=180u&&t<250u) || (t>=440u&&t<490u))return 0.f;
 return t<180u?1.f:(t<440u?.8f:1.f);
}
inline bool IndustryGroundStrike(uint32_t now,uint32_t phase){
 return (now+phase)%IndustryArcPeriod>=250u;
}
inline uint32_t IndustryArcEndpoint(uint32_t now,uint32_t phase,uint32_t seed,uint32_t count){
 if(count<=2||!IndustryGroundStrike(now,phase))return 1;
 const auto clock=uint32_t(now+phase);
 const auto random=ArcHash(clock/IndustryArcPeriod+seed*131u);
 const uint32_t choices=count-2;
 const uint32_t first=random%choices;
 const uint32_t offset=choices>1&&clock%IndustryArcPeriod>=490u?1u+(random>>16)%(choices-1):0u;
 return 2u+(first+offset)%choices;
}
inline std::array<Re3IndustryPoint,9> IndustryArcPoints(Re3IndustryPoint a,Re3IndustryPoint b,uint32_t now,uint32_t seed){
 std::array<Re3IndustryPoint,9> out{};const float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
 const float length=std::sqrt(dx*dx+dy*dy+dz*dz);
 const float jitter=std::clamp(length*.18f,0.f,2.1f);
 for(uint32_t i=0;i<out.size();++i){
  float t=float(i)/8.f,amp=(i==0||i==8)?0.f:jitter;
  auto random=[&](uint32_t axis){return float(ArcHash(seed*37u+(now/40u)*131u+i*17u+axis)%2001u)/1000.f-1.f;};
  out[i]={a.x+dx*t+amp*random(1),a.y+dy*t+amp*random(2),a.z+dz*t+amp*random(3)};
 }
 out.front()=a;out.back()=b;return out;
}
inline Re3IndustryPoint IndustryArcNearest(Re3IndustryPoint p,Re3IndustryPoint a,Re3IndustryPoint b){
 const float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z,length2=dx*dx+dy*dy+dz*dz;
 const float t=length2>0?std::clamp(((p.x-a.x)*dx+(p.y-a.y)*dy+(p.z-a.z)*dz)/length2,0.f,1.f):0;
 return {a.x+dx*t,a.y+dy*t,a.z+dz*t};
}
inline bool IndustryArcContact(const std::array<Re3IndustryPoint,9>&points,Re3IndustryPoint body,Re3IndustryPoint&contact){
 float best=IndustryArcContactRadius*IndustryArcContactRadius;bool hit=false;
 // Overlapping body spheres, from legs to shoulders, around the native ped origin.
 for(int h=-2;h<=2;++h){auto p=body;p.z+=h*.3f;
  for(size_t j=1;j<points.size();++j){auto q=IndustryArcNearest(p,points[j-1],points[j]);
   const float d=(p.x-q.x)*(p.x-q.x)+(p.y-q.y)*(p.y-q.y)+(p.z-q.z)*(p.z-q.z);
   if(d<=best){best=d;contact=q;hit=true;}
  }
 }return hit;
}
inline bool IndustryArcShockReady(uint32_t now,uint32_t last,bool previouslyHit){return !previouslyHit||uint32_t(now-last)>=IndustryArcShockCooldown;}
}
