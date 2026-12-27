#pragma once
#include "../mod_api/MenuService.h"
#include "../source/ArtworkScale.h"
#include <vector>
#include <cstring>
#include <cmath>
namespace gta2k_menu {
struct Image {
    int width=0,height=0,stride=0;std::vector<uint8_t> pixels;
    Image()=default;
    Image(int w,int h):width(w),height(h),stride(w*4),pixels(size_t(stride)*h){}
    explicit operator bool()const{return width>0 && height>0 && !pixels.empty();}
};
inline Image Read(const Re3MenuHost& host,const char* file,const char* name,uint32_t flags=0){
    Re3MenuImage info{sizeof(info)};
    const auto id=host.image_open(host.user,file,name,flags,&info);if(!id)return {};
    Image result;
    try{
        if(info.width>0 && info.height>0 && info.width<=4096 && info.height<=4096){
            result=Image(int(info.width),int(info.height));
            if(!host.image_read(host.user,id,result.pixels.data(),uint32_t(result.pixels.size()),uint32_t(result.stride)))result={};
        }
    }catch(...){host.image_close(host.user,id);throw;}
    host.image_close(host.user,id);return result;
}
inline Image Crop(const Image& source,int left,int top,int right,int bottom){
    if(!source || left<0 || top<0 || right>source.width || bottom>source.height || right<=left || bottom<=top)return {};
    Image result(right-left,bottom-top);
    for(int y=0;y<result.height;++y)std::memcpy(result.pixels.data()+y*result.stride,source.pixels.data()+(y+top)*source.stride+left*4,result.stride);
    return result;
}
inline Image Upscale(Image source,int longest){
    if(!source || longest<=std::max(source.width,source.height))return source;
    const float scale=float(longest)/std::max(source.width,source.height);
    Image result(int(std::lround(source.width*scale)),int(std::lround(source.height*scale)));
    gta2k_art::UpscaleAlpha(source.pixels.data(),source.width,source.height,source.stride,result.pixels.data(),result.width,result.height,result.stride);
    return result;
}
struct Texture {uint64_t id=0;int width=0,height=0;};
inline Texture Upload(const Re3MenuHost& host,const Image& image){
    if(!image)return {};return {host.texture_create(host.user,image.pixels.data(),image.width,image.height,image.stride),image.width,image.height};
}
// These square textures encode a 4:3 menu composition, not square-pixel art.
// Draw the complete composition inside the centered menu canvas.
inline void DrawReferenceBackdrop(const Re3MenuHost& host,const Texture& tex,float left,float right,float height){
    if(!tex.id || tex.width<=0 || tex.height<=0 || height<=0 || right<=left)return;
    const Re3MenuQuad art{left,0,right,height,.5f/tex.width,.5f/tex.height,1-.5f/tex.width,1-.5f/tex.height,{255,255,255,255}};
    host.texture_draw(host.user,tex.id,&art);
}

}
