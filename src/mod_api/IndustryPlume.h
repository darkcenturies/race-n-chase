#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace gta2k {
constexpr float IndustryPlumeRange=900.f;
constexpr unsigned IndustryPlumeBudget=320;
inline float IndustryPlumeDistanceFade(float distance) {
 const float t=std::clamp((IndustryPlumeRange-distance)/150.f,0.f,1.f);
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
 return tower?330+unsigned(170*sample):245+unsigned(340*sample);
}
struct PlumeProfile {float life,rise,size,opacity,drift,turn;};
inline PlumeProfile IndustryPlumeProfile(bool tower,uint32_t source,uint32_t stamp) {
 const float load=PlumeVariation(source*4211u+17u);
 const float puff=PlumeVariation(source*15287u+stamp);
 return {
  tower?10.5f+2.5f*puff:6.5f+2.7f*load+1.2f*puff,
  tower?4.9f+1.0f*puff:3.6f+1.35f*load+.65f*puff,
  tower?.84f+.32f*puff:.78f+.40f*puff,
  tower?.85f+.20f*puff:.72f+.30f*load+.23f*puff,
  .68f+.52f*load+.36f*puff,
  1.7f*(2.f*PlumeVariation(source*8713u+stamp)-1.f)
 };
}
struct PlumeSample {float x,y,z,size,alpha;};
// Absolute age avoids frame-rate accumulation. Start at the mouth, then
// let the common wind take over as the puff expands away from the stack.
inline PlumeSample SampleIndustryPlume(bool tower,float age,float phase,const PlumeProfile& p) {
 const float t=std::clamp(age/p.life,0.f,1.f);
 const float fade=std::clamp((1.f-t)/.53f,0.f,1.f);
 const float birth=std::clamp(age/(tower?.72f:.44f),0.f,1.f);
 const float spread=(tower?3.f:2.8f)*t;
 const float wind=age*(1.f-std::exp(-age*.23f))*p.drift;
 return {
  wind*2.2f+std::sin(phase+age*.67f)*spread,
  wind*.58f+std::cos(phase*.67f+age*.49f)*spread+p.turn*age*t,
  p.rise*age*(1.f-.24f*t),
  p.size*((tower?8.4f:2.45f)+(tower?1.33f:1.02f)*age),
  p.opacity*(tower?76.f:120.f)*birth*birth*(3.f-2.f*birth)*fade*fade*(3.f-2.f*fade)
 };
}
}
