#include "RncPlugin.h"
#include <algorithm>
#include <cmath>
#include <cstring>

RNC_EXPORT void Lod(float fov,float aspect,float& generation,float& distance) {
    generation=std::min(70.f/fov,2.2f);
    distance=std::min(distance*aspect/(4.f/3.f),2.2f);
}

RNC_EXPORT void Fit(float aspect,float& zoom,float& side,float& top,float& bottom) {
    // Keep the original aperture centred eight pixels high at 480p.
    const float ratio=aspect/((4.f/3.f)/.7f);
    if(ratio>1.f) {
        zoom=ratio;
        side=(1.f-1.f/ratio)*.5f;
        top=bottom=0.f;
        return;
    }
    const float offset=.75f*(8.f/480.f)*aspect;
    zoom=std::max(1.f,ratio+3.f*offset);
    const float margin=(1.f-ratio/zoom)*.5f;
    side=0.f;
    top=std::max(0.f,margin-offset/zoom);
    bottom=std::max(0.f,margin+offset/zoom);
}

RNC_EXPORT float MovieWidth(float width,double aspect) {
    return aspect>0 ? width/float(aspect) : width;
}

RNC_EXPORT unsigned HudStep(double& remainder,float step) {
    remainder+=step*20.0;
    const unsigned elapsed=unsigned(remainder);
    remainder-=elapsed;
    return elapsed;
}

RNC_EXPORT unsigned ScriptStep(unsigned now,unsigned previous) { return now-previous; }

RNC_EXPORT int SectorHull(const void* input,void* output) {
    struct Point { float x,y; };
    Point points[5];
    std::memcpy(points,input,sizeof(points));
#include "SectorHull.inc"
}

RNC_EXPORT int FrameLimit(unsigned index)
{
    constexpr int limits[] = {0, 60, 90, 120, 144};
    return index < 5 ? limits[index] : 0;
}

RNC_EXPORT float UiScale(int index) { return 1.f + (index - 2) * .1f; }

RNC_EXPORT void Filter(const unsigned char* input, int pitch, unsigned char* output,
                       int stride, int w, int h)
{
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned channels[3] = {};
            for (int i = 0; i < 21; ++i) {
                int sx = x + (w / 2 - x) * i / 160;
                int sy = y + (h / 2 - y) * i / 160;
                const auto* pixel = input + sy * pitch + sx * 4;
                for (int c = 0; c < 3; ++c) channels[c] += pixel[c];
            }
            auto* dst = output + y * stride + x * 4;
            for (int c = 0; c < 3; ++c) dst[c] = static_cast<unsigned char>(channels[c] / 21);
            dst[3] = 255;
        }
    }
}
