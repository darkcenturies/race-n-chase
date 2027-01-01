#pragma once
#include "IndustryPolicy.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace gta2k {
inline float IndustryPlumeDistanceFade(float distance) {
 const auto& plume=IndustrySettings().plume;
 if(!plume.fade)return 0.f;
 const float t=std::clamp((plume.range-distance)/plume.fade,0.f,1.f);
 return t*t*(3.f-2.f*t);
}
inline float PlumeVariation(uint32_t key) {
 key^=key>>16;
 key*=0x7feb352du;
 key^=key>>15;
 key*=0x846ca68bu;
 return float((key^(key>>16))&0xffffu)/65535.f;
}
inline unsigned IndustryPlumeDelay(bool tower,uint32_t source,uint32_t stamp) {
 const float sample=PlumeVariation(source*0x9e3779b9u+stamp);
 const auto& budget=IndustrySettings().plumeBudget;
 return tower?budget.towerDelay+unsigned(budget.towerJitter*sample):budget.stackDelay+unsigned(budget.stackJitter*sample);
}
struct PlumeProfile {float life,rise,size,opacity,drift,turn;};
inline PlumeProfile IndustryPlumeProfile(bool tower,uint32_t source,uint32_t stamp) {
 const float load=PlumeVariation(source*4211u+17u);
 const float puff=PlumeVariation(source*15287u+stamp);
 const auto& policy=IndustrySettings();
 const auto& a=policy.tower;
 const auto& b=policy.stack;
 const auto& plume=policy.plume;
 return {
  tower?a.life+a.lifePuff*puff:b.life+b.lifeLoad*load+b.lifePuff*puff,
  tower?a.rise+a.risePuff*puff:b.rise+b.riseLoad*load+b.risePuff*puff,
  tower?a.size+a.sizePuff*puff:b.size+b.sizePuff*puff,
  tower?a.opacity+a.opacityPuff*puff:b.opacity+b.opacityLoad*load+b.opacityPuff*puff,
  plume.drift+plume.load*load+plume.puff*puff,
  plume.turn*(2.f*PlumeVariation(source*8713u+stamp)-1.f)
 };
}
struct PlumeSample {float x,y,z,size,alpha;};
// Absolute age avoids frame-rate accumulation. Start at the mouth, then
// let the common wind take over as the puff expands away from the stack.
inline PlumeSample SampleIndustryPlume(bool tower,float age,float phase,const PlumeProfile& p) {
 const auto& policy=IndustrySettings();
 if(!policy.valid || p.life<=0)return {};
 const auto& a=policy.tower;
 const auto& b=policy.stack;
 const auto& plume=policy.plume;
 const float t=std::clamp(age/p.life,0.f,1.f);
 const float fade=std::clamp((1.f-t)/plume.fadeTail,0.f,1.f);
 const float birth=std::clamp(age/(tower?a.birth:b.birth),0.f,1.f);
 const float spread=(tower?a.spread:b.spread)*t;
 const float wind=age*(1.f-std::exp(-age*plume.wind))*p.drift;
 return {
  wind*plume.windX+std::sin(phase+age*plume.sweep)*spread,
  wind*plume.windY+std::cos(phase*plume.sweep+age*plume.sweepY)*spread+p.turn*age*t,
  p.rise*age*(1.f-plume.riseFall*t),
  p.size*((tower?a.start:b.start)+(tower?a.growth:b.growth)*age),
  p.opacity*(tower?a.alpha:b.alpha)*birth*birth*(3.f-2.f*birth)*fade*fade*(3.f-2.f*fade)
 };
}
}
