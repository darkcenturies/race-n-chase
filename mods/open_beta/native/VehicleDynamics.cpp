#include "RncPlugin.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <string>
#include "VehiclePolicies.inc"
namespace VehicleDynamics {
#include "VehicleConfiguration.inc"

// Editors may replace the file rather than modifying the original hard link.
// Check the installed mod path and keep the last good settings during a save.
static void ReloadOptions(Options& opts) {
    static ULONGLONG next = 0;
    const auto now = GetTickCount64();
    if (now < next || ini.empty()) return;
    next = now + 150;
    WIN32_FILE_ATTRIBUTE_DATA file{};
    static FILETIME previous{};
    if (!GetFileAttributesExA(ini.c_str(), GetFileExInfoStandard, &file) ||
        (!file.nFileSizeLow && !file.nFileSizeHigh) ||
        CompareFileTime(&file.ftLastWriteTime, &previous) == 0) return;
    opts = Options{};
    previous = file.ftLastWriteTime;
}

RNC_EXPORT const Options* RncSettings(const char* path) {
    if (ini.empty() && path) ini = path;
    return &Config();
}

RNC_EXPORT bool RncGlazing(unsigned alpha,const char* name) {
    if(!alpha || alpha==255) return false;
    return !name || !*name || !_stricmp(name,"@hite") || !_stricmp(name,"white128") ||
           (!_stricmp(name,"white") && alpha<240) || strstr(name,"glass") ||
           strstr(name,"shatt") || strstr(name,"window");
}

RNC_EXPORT bool RncWheel(const Tyre& tyre,Class type,int wheel,bool burst,bool broken,
    bool player,char drive,float spin,int slippingSide,bool burnout,float dt,
    float& thrust,float& brake,float& grip) {
    const bool flat=burst && Config().flat;
    if(flat) grip*=tyre.grip();
    if(broken) grip*=.66f;
    if(!spin || !player || !Driven(drive,wheel)) return flat;
    // Zero grip means the Burnouts provider has released this axle.
    if(grip<=0.f) return flat;
    if(!burnout && Config().diff && Dynamics(type).open && (wheel & 2)!=slippingSide) {
        thrust=std::min(thrust,.18f*grip*dt);
    } else if(burnout) {
        brake=0;
        grip*=.04f;
        thrust=std::max(thrust,.001f);
    } else {
        grip*=1.f-.86f*spin;
        thrust*=1.f+1.55f*spin;
    }
    return flat;
}

RNC_EXPORT void RncDeform(const Tyre& tyre,const void* source,void* target,int count,float y,float z) {
    struct Vertex { float x,y,z; };
    const auto* src=static_cast<const unsigned char*>(source);
    auto* dst=static_cast<unsigned char*>(target);
    for(int i=0;i<count;++i) {
        Vertex v;
        std::memcpy(&v,src+i*sizeof(v),sizeof(v));
        const float lift=tyre.compression(-(v.y*y+v.z*z),v.y*v.y+v.z*v.z);
        v.y+=lift*y;
        v.z+=lift*z;
        v.x+=lift*.30f*std::clamp(v.x*6.f,-1.f,1.f);
        std::memcpy(dst+i*sizeof(v),&v,sizeof(v));
    }
}

RNC_EXPORT bool RncBreakable(const char* model) {
    char name[48];
    strncpy_s(name,model,_TRUNCATE);
    _strlwr_s(name);
    for (const char* fragment : {"fence","sign","box","crate","barrier","bollard","railng","barric","roadwork"})
        if(strstr(name,fragment))return true;
    return false;
}
}
