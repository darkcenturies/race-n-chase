#include "RncPlugin.h"
#include "BetaHud.h"

using Span = void (*)(void*,float,float,float,float,unsigned);
struct CashSink {
    void* target;
    Span submit;
    void span(float l, float t, float r, float b, unsigned ink) {
        submit(target,l,t,r,b,ink);
    }
};

RNC_EXPORT void Cash(const unsigned short* text, unsigned colour, float depth, void* context, Span span) {
    CashSink sink{context,span};
    BetaHud::cash(text,colour,depth,sink);
}
