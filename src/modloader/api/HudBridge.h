#pragma once
#include "RncPlugin.h"

namespace BetaHud {
struct Ramp { unsigned top,middle,bottom; };

template<class Sink>
bool cash(const unsigned short* text, unsigned colour, float depth, Sink& sink) {
    using Span = void (*)(void*,float,float,float,float,unsigned);
    using Draw = void (*)(const unsigned short*,unsigned,float,void*,Span);
    static auto fn = RncPlugin::resolve<Draw>("BasicMoneyFont","Cash");
    if (!fn) return false;
    fn(text,colour,depth,&sink,[](void* data,float l,float t,float r,float b,unsigned ink) {
        static_cast<Sink*>(data)->span(l,t,r,b,ink);
    });
    return true;
}

inline float headingShadow(float scale) {
    static auto fn=RncPlugin::resolve<float(*)(float)>("BetaHud","HeadingShadow");
    return fn ? fn(scale) : 0.f;
}
inline float counterShadow(float height) {
    static auto fn=RncPlugin::resolve<float(*)(float)>("BetaHud","CounterShadow");
    return fn ? fn(height) : 0.f;
}
inline unsigned weaponInk(unsigned red,float t) {
    static auto fn=RncPlugin::resolve<unsigned(*)(unsigned,float)>("BetaHud","Ink");
    return fn ? fn(red,t) : 0;
}
inline unsigned colour(unsigned index) {
    static auto fn=RncPlugin::resolve<unsigned(*)(unsigned)>("BetaHud","Colour");
    return fn ? fn(index) : 0;
}
inline const Ramp* ramp(unsigned rgb,bool mission,bool counter) {
    static auto fn=RncPlugin::resolve<const Ramp*(*)(unsigned,bool,bool)>("BetaHud","Ramp");
    return fn ? fn(rgb,mission,counter) : nullptr;
}
}

namespace BetaResults {
inline float captionBottom(float height) {
    static auto fn=RncPlugin::resolve<float(*)(float)>("BetaHud","Caption");
    return fn ? fn(height) : 0.f;
}
inline bool mission(const unsigned short* text) {
    static auto fn=RncPlugin::resolve<bool(*)(const unsigned short*)>("BetaHud","Mission");
    return fn && fn(text);
}
inline void hideReward(unsigned short* text) {
    static auto fn=RncPlugin::resolve<void(*)(unsigned short*)>("BetaHud","HideReward");
    if(fn)fn(text);
}
template<class Batch> bool draw(const unsigned short* text,float w,float h,Batch& batch,bool alert) {
    using Strip=void (*)(void*,char,int,int,float,float,float,float,unsigned,unsigned);
    using Draw=bool (*)(const unsigned short*,float,float,void*,Strip,bool);
    static auto fn=RncPlugin::resolve<Draw>("BetaHud","Result");
    return fn && fn(text,w,h,&batch,
        [](void* data,char ch,int pixels,int half,float l,float t,float r,float b,unsigned top,unsigned bottom) {
            static_cast<Batch*>(data)->strip(ch,pixels,half,l,t,r,b,top,bottom);
        },alert);
}
}
