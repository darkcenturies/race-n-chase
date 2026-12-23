#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace gta2k_art {
// Stock loading pictures include unused black rows below their illustration.
// Retain all content, and reject large blank areas that may be intentional art.
inline int ContentHeight(const std::uint8_t* pixels,int width,int height,int stride){
    int content=height;
    while(content>0){
        const auto* row=pixels+(content-1)*stride;
        bool blank=true;
        for(int x=0;x<width;++x){
            const auto* p=row+x*4;
            if(p[3] && (p[0]>3 || p[1]>3 || p[2]>3)){blank=false;break;}
        }
        if(!blank)break;
        --content;
        if(height-content>height/4)return height;
    }
    return content>0 && height-content>=std::max(1,height/32)?content:height;
}
struct Tap {std::array<int,4> index;std::array<float,4> weight;};
inline std::vector<Tap> Taps(int source,int target){
    std::vector<Tap> taps(target);
    for(int x=0;x<target;++x){
        const float position=(x+.5f)*source/target-.5f;
        const int base=int(std::floor(position));const float t=position-base,t2=t*t,t3=t2*t;
        taps[x].weight={-.5f*t+t2-.5f*t3,1-2.5f*t2+1.5f*t3,.5f*t+2*t2-1.5f*t3,-.5f*t2+.5f*t3};
        for(int i=0;i<4;++i)taps[x].index[i]=std::clamp(base+i-1,0,source-1);
    }
    return taps;
}
// Separable Catmull-Rom interpolation. It resamples the original colours and
// outlines without generating artwork; intermediate values retain precision.
inline void Upscale(const std::uint8_t* source,int width,int height,int stride,
                    std::uint8_t* target,int targetWidth,int targetHeight,int targetStride){
    const auto horizontal=Taps(width,targetWidth),vertical=Taps(height,targetHeight);
    std::vector<float> intermediate(std::size_t(height)*targetWidth*4);
    for(int y=0;y<height;++y)for(int x=0;x<targetWidth;++x)for(int c=0;c<4;++c){
        float value=0;for(int i=0;i<4;++i)value+=source[y*stride+horizontal[x].index[i]*4+c]*horizontal[x].weight[i];
        intermediate[(std::size_t(y)*targetWidth+x)*4+c]=value;
    }
    for(int y=0;y<targetHeight;++y)for(int x=0;x<targetWidth;++x)for(int c=0;c<4;++c){
        float value=0;for(int i=0;i<4;++i)value+=intermediate[(std::size_t(vertical[y].index[i])*targetWidth+x)*4+c]*vertical[y].weight[i];
        target[y*targetStride+x*4+c]=std::uint8_t(std::clamp(int(std::lround(value)),0,255));
    }
}
struct Fit {float left,top,right,bottom;};
// Straight-alpha interpolation mixes invisible background colours into edges.
// Resample premultiplied colour, then restore straight alpha for the renderer.
inline void UpscaleAlpha(const std::uint8_t* source,int width,int height,int stride,
    std::uint8_t* target,int targetWidth,int targetHeight,int targetStride){
    std::vector<std::uint8_t> premultiplied(std::size_t(width)*height*4);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const auto* p=source+y*stride+x*4;auto* q=premultiplied.data()+(std::size_t(y)*width+x)*4;
        q[3]=p[3];for(int c=0;c<3;++c)q[c]=(unsigned(p[c])*p[3]+127)/255;
    }
    Upscale(premultiplied.data(),width,height,width*4,target,targetWidth,targetHeight,targetStride);
    for(int y=0;y<targetHeight;++y)for(int x=0;x<targetWidth;++x){
        auto* p=target+y*targetStride+x*4;
        for(int c=0;c<3;++c)p[c]=p[3]?std::uint8_t((std::min)(255u,(unsigned(p[c])*255+p[3]/2)/p[3])):0;
    }
}
inline Fit Contain(float left,float top,float right,float bottom,int width,int height){
    const auto scale=std::min((right-left)/width,(bottom-top)/height);
    const float w=width*scale,h=height*scale;
    return {left+(right-left-w)/2,top+(bottom-top-h)/2,left+(right-left+w)/2,top+(bottom-top+h)/2};
}
}
