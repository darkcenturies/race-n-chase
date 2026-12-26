#include "Re3ModApi.h"
#include "InterfaceService.h"
#include <cmath>
#include <cstdio>

namespace {
constexpr uint32_t ink=0x07121cff, gold=0xffd681ff, coral=0xff634aff;
using Canvas=InterfaceCanvas;
void label(const Canvas& c,const char* text,float x,float y,float scale,float width,uint32_t colour,int font,int align){
    c.text(text,x+1.6f,y+2,scale,width,ink,font,align);
    c.text(text,x,y,scale,width,colour,font,align);
}
#ifdef HARBOR_MENU
using namespace HarborActions;
int layout(int pause,int map,int photo,int* out){
    const int start[]={Game,Options,Character,Exit,Controls,Audio,Display,Language};
    const int play[]={Resume,map?Map:Controls,Brief,Stats,Game,Options,photo?Photo:Character,Exit};
    for(int i=0;i<8;i++)out[i]=pause?play[i]:start[i];
    return 8;
}
int move(int i,int dx,int dy){
    return ((i+dx+4)%4)+4*((i/4+dy+2)%2);
}
void waterfront(const Canvas& c){
    float w=c.width;
    auto box=[&](float x,float y,float a,float b,uint32_t col){c.fill(x,y,x+a,y+b,col,col);};
    auto line=[&](float x,float y,float a,float b,float t,uint32_t col){
        float v[]={x,y,a,b,a,b+t,x,y+t};c.quad(v,col);
    };
    c.fill(0,0,w,245,0x18394eff,0xfc9463ff);
    c.fill(0,113,w,237,0xff906000,0xffbc73ff);
    float sun=w*.68f;
    for(int i=-47;i<48;i++){
        float r=sqrtf(48*48.f-i*i);
        box(sun-r,143.f+i,2*r,1.1f,0xffdf96ff);
    }
    unsigned seed=93;
    auto pick=[&](int n){seed=seed*1664525u+1013904223u;return (seed>>8)%n;};
    for(int i=0;i<26;i++)box(pick(int(w)),70+pick(108),20+pick(120),1+pick(3),0xffbd8236);
    for(int layer=0;layer<3;layer++){
        uint32_t tint[]={0x996361ff,0x534659ff,0x223041ff};
        for(float x=0;x<w;){
            float width=9+pick(22),y=202+layer*16.f-pick(47);
            if(pick(7)==0)y-=pick(43);
            box(x,y,width,252-y,tint[layer]);
            box(x+3,y-5,width-6,5,tint[layer]);
            if(pick(3)==0)box(x+width/2,y-19,1,16,tint[layer]);
            if(layer)for(float j=y+5;j<231;j+=6)for(float k=x+3;k<x+width-2;k+=5)
                if(!pick(6))box(k,j,2,2,0xfab177af);
            x+=width+pick(4);
        }
    }
    c.fill(0,240,w,320,0xbb6e53ff,ink);
    for(int i=0;i<220;i++)box(pick(int(w)),243+pick(67),3+pick(31),1,0x16263788);
    for(int i=0;i<45;i++)box(sun-45+pick(76),241+pick(54),3+pick(24),1,0xffca7177);
    // Steel trusses and suspended spans.
    float left=w*.59f,span=w*.27f;
    for(int i=0;i<2;i++){
        float x=left+i*span;
        for(int p=0;p<2;p++)box(x+p*17,76,6,181,ink);
        for(int j=0;j<5;j++){
            line(x,84+j*31,x+19,110+j*31,4,ink);
            line(x,110+j*31,x+19,84+j*31,4,ink);
        }
        box(x-3,80,29,6,ink);box(x-5,245,33,12,ink);
        box(x+2,72,2,3,coral);
    }
    for(int i=-1;i<2;i++){
        float prev=i==0?82:179;
        for(int j=1;j<=30;j++){
            float u=j/30.f,x=left+11+span*(i+u);
            float slope=i<0?u:1-u;
            float y=i==0?82+332*u*(1-u):179-97*slope*slope;
            line(x-span/30,prev,x,y,2,ink);box(x,y,1,188-y,ink);prev=y;
        }
    }
    box(0,186,w,9,ink);
    for(float x=3;x<w;x+=14)box(x,184,2,2,gold);
    c.fill(0,253,w,319,0x07121c00,ink);
    box(0,319,w,161,ink);
}
int paint(const Canvas* canvas,int paused,const int* items,int selected,float mx,float my){
    const auto& c=*canvas;
    waterfront(c);
    const float w=c.width;
    if(!items){c.fill(0,0,w,480,0x07121cb3,0x07121ce0);return -1;}
    float x=w*.061f;
    label(c,"LIBERTY CITY",x,34,.86f,w*.36f,gold,0,0);
    label(c,"HARBOR",x-3,51,2.38f,w*.25f,0xffecbaff,1,0);
    label(c,"NIGHTS",x-3,107,2.38f,w*.25f,coral,1,0);
    label(c,"F O R E V E R",x,160,.83f,w*.36f,gold,0,0);
    const char* names[]={"Resume","Game","Options","Quit","Map","Briefs","Stats","Controls","Audio","Display","Character","Photo","Language"};
    float step=(w-2*x)/4;
    int hover=-1;
    for(int i=0;i<8;i++){
        float cx=x+(i%4+.5f)*step,y=315+i/4*48;
        if(fabsf(cx-mx)<step*.5f && my>=y && my<y+43)hover=i;
        label(c,names[items[i]],cx,y,1.11f,step-12,i==selected?coral:gold,1,1);
        if(i==selected)c.fill(cx-17,y+36,cx+17,y+38,coral,coral);
    }
    c.fill(x,416,w-x,417,0x49606aff,0x49606aff);
    label(c,paused?"PAUSED":"MAIN MENU",x,430,.65f,w*.28f,gold,0,0);
    label(c,"ARROWS   MOVE      ENTER   SELECT      ESC   BACK",w-x,430,.58f,w*.58f,0xb4ccd1ff,0,2);
    return hover;
}
const InterfaceMenu service{layout,move,paint};
constexpr char id[]="harbor-menu";
#else
void draw(const Canvas* canvas,const InterfaceStatus* s){
    const auto& c=*canvas;
    float right=c.width-26,x=right-69;
    char text[48];
    snprintf(text,sizeof text,"%02d:%02d",s->hour,s->minute);
    label(c,text,x,13,1.03f,104,gold,0,2);
    snprintf(text,sizeof text,"$%08d",s->money);
    label(c,text,x,37,.89f,126,0x94d6acff,0,2);
    auto bar=[&](float y,int value,uint32_t colour){
        c.fill(x-108,y,x+2,y+11,ink,ink);
        c.fill(x-106,y+2,x,y+9,0x433e46ff,0x433e46ff);
        if(value>0)c.fill(x-106,y+2,x-106+1.06f*(value>100?100:value),y+9,colour,colour);
    };
    if(s->armour>0)bar(60,s->armour,0x7dbcedff);
    bar(73,s->health,s->health<20 && s->flash?0xffefe3ff:coral);
    c.fill(x+8,20,right,84,ink,ink);
    c.fill(x+10,22,right-2,82,0x223141ff,0x14202fff);
    c.weapon(c.sprite,x+11,22,55);
    if(s->ammo>=0){
        snprintf(text,sizeof text,"%d-%d",s->ammo-s->clip,s->clip);
        label(c,text,x+38,68,.59f,56,0xfff0ccff,0,1);
    }
    for(int i=0;i<6;i++)label(c,"]",right-10-19*i,87,.8f,18,i<s->stars?gold:0x344150ff,1,1);
}
const InterfaceHud service{draw};
constexpr char id[]="harbor-hud";
#endif
uint32_t Start(const char*,void** user){*user=nullptr;return RE3_MOD_OK;}
void Event(void*,uint32_t){}
void Stop(void*){}
const void* Service(void*,uint32_t v){return v==1?&service:nullptr;}
const Re3ModuleDefinition module{sizeof(Re3ModuleDefinition),RE3_MOD_API_VERSION,id,Start,Event,Stop,Service};
}
extern "C" __declspec(dllexport) const Re3ModuleDefinition* Re3QueryModule(uint32_t v){
    return v==RE3_MOD_API_VERSION?&module:nullptr;
}
