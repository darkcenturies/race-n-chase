#pragma once
#include <stdint.h>

// Borrowed, synchronous drawing functions. Coordinates are in 480-high units.
struct InterfaceCanvas {
    float width;
    void (*fill)(float,float,float,float,uint32_t,uint32_t);
    void (*quad)(const float*,uint32_t);
    void (*text)(const char*,float,float,float,float,uint32_t,int,int);
    void* sprite;
    void (*weapon)(void*,float,float,float);
};
namespace HarborActions { enum InterfaceAction {
    Resume,Game,Options,Exit,Map,Brief,Stats,Controls,Audio,Display,Character,Photo,Language
}; }
struct InterfaceStatus {
    int hour,minute,money,health,armour,stars,ammo,clip,flash;
};
struct InterfaceMenu {
    int (*layout)(int paused,int map,int photo,int* entries);
    int (*move)(int index,int horizontal,int vertical);
    int (*paint)(const InterfaceCanvas*,int paused,const int* entries,int selected,float mouseX,float mouseY);
};
struct InterfaceHud {
    void (*draw)(const InterfaceCanvas*,const InterfaceStatus*);
};
