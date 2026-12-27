#include "RncPlugin.h"
#include "BetaHud.h"
#include "BetaResults.h"

using Text = unsigned short;
using Strip = void (*)(void*,char,int,int,float,float,float,float,unsigned,unsigned);
struct Sink {
    void* target;
    Strip submit;
    void strip(char c,int pixels,int half,float l,float t,float r,float b,unsigned top,unsigned bottom) {
        submit(target,c,pixels,half,l,t,r,b,top,bottom);
    }
};
RNC_EXPORT bool Result(const Text* text,float w,float h,void* context,Strip strip,bool alert) {
    Sink sink{context,strip};
    return BetaResults::draw(text,w,h,sink,alert);
}
RNC_EXPORT bool Mission(const Text* text) { return BetaResults::mission(text); }
RNC_EXPORT void HideReward(Text* text) { BetaResults::hideReward(text); }
RNC_EXPORT float Caption(float height) { return BetaResults::captionBottom(height); }
RNC_EXPORT float CounterShadow(float height) { return BetaHud::counterShadow(height); }
RNC_EXPORT float HeadingShadow(float scale) { return BetaHud::headingShadow(scale); }
RNC_EXPORT unsigned Ink(unsigned red,float t) { return BetaHud::weaponInk(red,t); }
RNC_EXPORT unsigned Colour(unsigned index) {
    constexpr unsigned ink[]{0xce4228,0xfec979,0xf26b33,0xe2da6f,0xff0000,
                             BetaResults::objective,BetaResults::face,0x509bff};
    return index < sizeof(ink)/sizeof(*ink) ? ink[index] : 0;
}
RNC_EXPORT const BetaHud::Ramp* Ramp(unsigned rgb,bool mission,bool counter) {
    if (mission && rgb==BetaHud::mission.middle) return &BetaHud::mission;
    if (counter && rgb==BetaHud::countdown.middle) return &BetaHud::countdown;
    return nullptr;
}
