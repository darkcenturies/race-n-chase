#if defined(RW_D3D9) || defined(RW_D3D11)
#define WITHD3D
#endif
#include "common.h"
#include "TextureMipmapHost.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <array>
#include <cstring>
#ifdef RW_D3D11
#include <d3d11.h>
#include <wrl/client.h>
namespace rw::d3d11 {
bool PrepareStreamedRgbaTexture(const Image* const*,int32,ID3D11Texture2D**,ID3D11ShaderResourceView**,ID3D11Device*);
void PublishStreamedRgbaTexture(Raster*,const Image* const*,int32,ID3D11Texture2D*,ID3D11ShaderResourceView*);
ID3D11Device* StreamedTextureDevice();
ID3D11Device* StreamedTextureWorkerDevice();
}
#endif
#if defined(RW_D3D11) && defined(_MSC_VER)
#include <ppl.h>
#include <atomic>
#include <list>
#include <new>
#endif

namespace {
Re3TextureMipStats statistics{};
void Failed(rw::Texture* texture,const char* reason){
 if(statistics.failed++<16)std::fprintf(stderr,"Texture mip completion failed: %s format=%x levels=%d size=%dx%d (%s)\n",texture->name,texture->raster->format,texture->raster->getNumLevels(),texture->raster->width,texture->raster->height,reason);
#ifdef RW_D3D9
 if(statistics.failed<=16){const auto* n=PLUGINOFFSET(rw::d3d::D3dRaster,texture->raster,rw::d3d::nativeRasterOffset);std::fprintf(stderr,"Native texture format=%x custom=%d\n",n->format,int(n->customFormat));}
#endif
}
const std::array<float,256>& DecodeTable(){
 static const auto table=[](){std::array<float,256> values{};for(unsigned i=0;i<256;++i){const float v=i/255.f;values[i]=v<=.04045f?v/12.92f:std::pow((v+.055f)/1.055f,2.4f);}return values;}();
 return table;
}
unsigned char EncodeSrgb(float linear)
{
 const float srgb=linear<=.0031308f?12.92f*linear:1.055f*std::pow(linear,1/2.4f)-.055f;
 return static_cast<unsigned char>(std::lround(255*srgb));
}
constexpr unsigned srgbBins=8192;
struct SrgbEncoding {
 std::array<unsigned char,srgbBins+1> buckets{};
 std::array<float,256> lighter{};

 unsigned char Encode(float linear) const
 {
  const float value=std::clamp(linear,0.f,1.f);
  const auto lower=static_cast<unsigned>(value*srgbBins);
  const auto code=buckets[lower];
  return static_cast<unsigned char>(code+(value>=lighter[code]));
 }
};
const SrgbEncoding& EncodeTable()
{
 static const auto table=[](){
  SrgbEncoding encoding;
  encoding.lighter.fill(2.f);
  for(unsigned i=0;i<=srgbBins;++i)
   encoding.buckets[i]=EncodeSrgb(float(i)/srgbBins);
  for(unsigned i=0;i<srgbBins;++i){
   const auto code=encoding.buckets[i];
   if(code==encoding.buckets[i+1])continue;
   // Each bucket is narrower than a single sRGB quantization step. Locate
   // the original encoder's transition on the float grid once per step.
   float lo=float(i)/srgbBins,hi=float(i+1)/srgbBins;
   while(true){
    const float mid=(lo+hi)*.5f;
    if(mid==lo || mid==hi)break;
    if(EncodeSrgb(mid)==code)lo=mid;
    else hi=mid;
   }
   encoding.lighter[code]=hi;
  }
  return encoding;
 }();
 return table;
}
rw::Image* ReadLevel(rw::Raster* raster,int level){
 if(!raster->lock(level,rw::Raster::LOCKREAD))return nullptr;
 rw::Image* image=nullptr;
#ifdef RW_D3D9
 const auto* native=PLUGINOFFSET(rw::d3d::D3dRaster,raster,rw::d3d::nativeRasterOffset);
 const int format=raster->format&0xf00;
 // DXT2/4 have DXT3/5 block layouts with premultiplied RGB. The pinned
 // decoder only exposes the latter pair; undo premultiplication before the
 // linear, alpha-weighted mip filter consumes these decoded source pixels.
 if(native->customFormat && (native->format==0x32545844 || native->format==0x34545844)){
  image=rw::Image::create((std::max)(4,raster->width),(std::max)(4,raster->height),32);
  if(image){image->allocate();if(!image->pixels){image->destroy();image=nullptr;}}
  if(image){
   image->setPixelsDXT(native->format==0x32545844?3:5,raster->pixels);
   image->width=raster->width;image->height=raster->height;
   for(int y=0;y<image->height;++y)for(int x=0;x<image->width;++x){auto* p=image->pixels+y*image->stride+x*4;
    for(int c=0;c<3;++c)p[c]=p[3]?static_cast<unsigned char>((std::min)(255,(int(p[c])*255+p[3]/2)/p[3])):0;
   }
  }
 }else
 // The pinned librw decoder does not implement these uncompressed formats.
 // Decode the locked level ourselves, and always release the lock on failure.
 if(!native->customFormat && !(raster->format&(rw::Raster::PAL4|rw::Raster::PAL8)) &&
    (format==rw::Raster::C565 || format==rw::Raster::C4444 || format==rw::Raster::LUM8)){
  image=rw::Image::create(raster->width,raster->height,32);
  if(image){image->allocate();if(!image->pixels){image->destroy();image=nullptr;}}
  if(image)for(int y=0;y<image->height;++y)for(int x=0;x<image->width;++x){
   const auto* in=raster->pixels+y*raster->stride+x*(format==rw::Raster::LUM8?1:2);
   auto* out=image->pixels+y*image->stride+x*4;
   const unsigned v=in[0]+(format==rw::Raster::LUM8?0:unsigned(in[1])<<8);
   if(format==rw::Raster::C565){out[0]=((v>>11)&31)*255/31;out[1]=((v>>5)&63)*255/63;out[2]=(v&31)*255/31;out[3]=255;}
   else if(format==rw::Raster::C4444){out[0]=((v>>8)&15)*17;out[1]=((v>>4)&15)*17;out[2]=(v&15)*17;out[3]=(v>>12)*17;}
   else {out[0]=out[1]=out[2]=in[0];out[3]=255;}
  }
 }else
#endif
 image=raster->toImage();
 raster->unlock(level);
 if(image){image->unpalettize(true);image->convertTo32();}
 return image;
}
rw::Image* AllocateReduced(const rw::Image* input){
 auto* out=rw::Image::create((std::max)(1,input->width/2),(std::max)(1,input->height/2),32);if(!out)return nullptr;
 out->allocate();if(!out->pixels){out->destroy();return nullptr;}
 return out;
}

void ReduceInto(const rw::Image* input,rw::Image* out,[[maybe_unused]] bool parallelRows){
 // Area filtering, linear RGB and premultiplied alpha. Include odd-size edge
 // texels; transparent texel colour must not create dark fringes on cutouts.
 const bool doubleWidth=input->width==2*out->width;
 const auto& decode=DecodeTable();
 const auto& encode=EncodeTable();
 const auto row=[&](int y){
  const int y0=y*input->height/out->height,y1=(y+1)*input->height/out->height;
  for(int x=0;x<out->width;++x){
   const int x0=doubleWidth?2*x:x*input->width/out->width;
   const int x1=doubleWidth?x0+2:(x+1)*input->width/out->width;
   float sum[3]{},alpha=0;
   for(int sy=y0;sy<y1;++sy)for(int sx=x0;sx<x1;++sx){
    const auto* p=input->pixels+sy*input->stride+sx*4;const float a=p[3]/255.f;
    for(int c=0;c<3;++c)sum[c]+=decode[p[c]]*a;
    alpha+=a;
   }
   auto* p=out->pixels+y*out->stride+x*4;
   for(int c=0;c<3;++c)p[c]=encode.Encode(alpha>0?sum[c]/alpha:0);
   p[3]=static_cast<unsigned char>(std::lround(255*alpha/((x1-x0)*(y1-y0))));
  }
 };
#if defined(RW_D3D11) && defined(_MSC_VER)
 // Only filter disjoint CPU rows on workers. Raster allocation and D3D11
 // uploads stay on the engine thread, and the level is finished before use.
 if(parallelRows && size_t(out->width)*out->height>=65536){
  concurrency::parallel_for(0,8,[&](int stripe){
    const int end=(stripe+1)*out->height/8;
    for(int y=stripe*out->height/8;y<end;++y)row(y);
  });
 }else
#endif
  for(int y=0;y<out->height;++y)row(y);
}

rw::Image* Reduce(const rw::Image* input){
 auto* out=AllocateReduced(input);
 if(out)ReduceInto(input,out,true);
 return out;
}
#ifdef RW_D3D11
bool CopyRgbaMip(rw::Raster* source,rw::Raster* destination,int level)
{
 if(!source->lock(level,rw::Raster::LOCKREAD))return false;
 if(!destination->lock(level,rw::Raster::LOCKWRITE|rw::Raster::LOCKNOFETCH)){
  source->unlock(level);return false;
 }
 for(int y=0;y<source->height;++y)
  std::memcpy(destination->pixels+y*destination->stride,source->pixels+y*source->stride,source->width*4u);
 destination->unlock(level);
 source->unlock(level);
 return true;
}

bool GenerateRgbaMips(rw::Raster* source,rw::Raster* destination,int existing,int required)
{
 auto* image=ReadLevel(source,existing-1);
 if(!image)return false;
 bool okay=true;
 for(int level=existing;okay && level<required;++level){
  auto* next=Reduce(image);
  image->destroy();image=next;
  if(!image || !destination->lock(level,rw::Raster::LOCKWRITE|rw::Raster::LOCKNOFETCH)){
   okay=false;break;
  }
  for(int y=0;y<image->height;++y)
   std::memcpy(destination->pixels+y*destination->stride,image->pixels+y*image->stride,image->width*4u);
  destination->unlock(level);
 }
 if(image)image->destroy();
 return okay;
}

bool PopulateRgbaMips(rw::Raster* source,rw::Raster* destination,int existing,int required)
{
 for(int level=0;level<existing;++level)
  if(!CopyRgbaMip(source,destination,level))return false;
 return GenerateRgbaMips(source,destination,existing,required);
}
#endif
}
Re3TextureMipStats Re3TextureMipStatistics(){return statistics;}
#ifdef RW_D3D11
namespace {
struct PreparedMipChain {
 rw::Texture* texture=nullptr;
 std::array<rw::Image*,15> images{};
 Microsoft::WRL::ComPtr<ID3D11Texture2D> nativeTexture;
 Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> nativeView;
 int count=0;

 ~PreparedMipChain(){
  for(auto* image:images)if(image)image->destroy();
 }

 bool Allocate(rw::Texture* input){
  auto* source=input->raster;
  if((source->platform!=rw::PLATFORM_D3D8 && source->platform!=rw::PLATFORM_D3D9) ||
     source->type!=rw::Raster::TEXTURE || (source->format&(rw::Raster::MIPMAP | rw::Raster::AUTOMIPMAP)) ||
     source->getNumLevels()!=1 || source->width<1 || source->height<1)
   return false;

  count=rw::Raster::calculateNumLevels(source->width,source->height);
  if(count<=1 || count>int(images.size()))return false;
  images[0]=source->toImage();
  if(!images[0] || !images[0]->pixels)return false;
  images[0]->convertTo32();
  if(images[0]->depth!=32)return false;

  for(int level=1;level<count;++level){
   images[level]=AllocateReduced(images[level-1]);
   if(!images[level])return false;
  }
  texture=input;
  return true;
 }

 void Filter(bool parallelRows) const{
  for(int level=1;level<count;++level)ReduceInto(images[level-1],images[level],parallelRows);
 }

 void PrepareNative(ID3D11Device* device=nullptr){
  rw::d3d11::PrepareStreamedRgbaTexture(images.data(),count,&nativeTexture,&nativeView,device);
 }

 bool Publish(){
  if(!nativeView)PrepareNative();
  if(!nativeView)return false;
  auto* source=texture->raster;
  auto* complete=rw::Raster::create(source->width,source->height,32,
      rw::Raster::TEXTURE | rw::Raster::C8888 | rw::Raster::MIPMAP | rw::Raster::DONTALLOCATE);
  if(!complete)return false;
  rw::d3d11::PublishStreamedRgbaTexture(complete,images.data(),count,nativeTexture.Detach(),nativeView.Detach());

  // Keep palette/padding classification and publish only the complete chain.
  const auto* original=PLUGINOFFSET(rw::d3d::D3dRaster,source,rw::d3d::nativeRasterOffset);
  auto* target=PLUGINOFFSET(rw::d3d::D3dRaster,complete,rw::d3d::nativeRasterOffset);
  target->hasAlpha=original->hasAlpha;
  texture->raster=complete;
  texture->setFilter(rw::Texture::LINEARMIPLINEAR);
  source->destroy();
  ++statistics.generated;
  return true;
 }
};

thread_local Re3StreamedTextureBatch* currentBatch;
}

struct Re3StreamedTextureBatch::Work {
#ifdef _MSC_VER
 std::list<PreparedMipChain> images;
 concurrency::task_group filter;
 std::atomic<unsigned> pending{0};
 Microsoft::WRL::ComPtr<ID3D11Device> device{rw::d3d11::StreamedTextureWorkerDevice()};
#endif
};

Re3StreamedTextureBatch::Re3StreamedTextureBatch(){
#ifdef _MSC_VER
 work=new(std::nothrow) Work;
#endif
}

Re3StreamedTextureBatch::~Re3StreamedTextureBatch(){
#ifdef _MSC_VER
 if(work){
  // A malformed dictionary can fail before publication. Tasks only own
  // decoded images, so destroyed textures cannot be observed by a worker.
  work->filter.wait();
  delete work;
 }
#endif
}

Re3StreamedTextureBatch::CaptureScope::CaptureScope(Re3StreamedTextureBatch& batch)
 : previous(currentBatch)
{
 currentBatch=batch.work?&batch:nullptr;
}

Re3StreamedTextureBatch::CaptureScope::~CaptureScope(){
 currentBatch=previous;
}

bool Re3StreamedTextureBatch::Ready() const{
#ifdef _MSC_VER
 return !work || work->pending.load(std::memory_order_acquire)==0;
#else
 return true;
#endif
}

bool Re3StreamedTextureBatch::Finish(){
#ifdef _MSC_VER
 if(work){
  work->filter.wait();
  for(auto& prepared:work->images){
   ++statistics.workerFiltered;
   if(work->device && work->device.Get()!=rw::d3d11::StreamedTextureDevice()){
    prepared.nativeView.Reset();
    prepared.nativeTexture.Reset();
   }
   statistics.workerCreated+=bool(prepared.nativeView);
   if(prepared.Publish())continue;
   auto* texture=prepared.texture;
   auto* converted=rw::Raster::convertTexToCurrentPlatform(texture->raster);
   if(!converted)return false;
   texture->raster=converted;
   Re3CompleteTextureMips(texture);
  }
 }
#endif
 return true;
}

bool Re3QueueSingleLevelD3D11Texture([[maybe_unused]] rw::Texture* texture){
#ifdef _MSC_VER
 if(currentBatch && texture->raster->width*texture->raster->height>=16384){
  auto& work=*currentBatch->work;
  auto& job=work.images.emplace_back();
  if(job.Allocate(texture)){
   auto* device=work.device.Get();
   work.pending.fetch_add(1,std::memory_order_relaxed);
   work.filter.run([&job,&pending=work.pending,device]{
    job.Filter(false);
    if(device)job.PrepareNative(device);
    pending.fetch_sub(1,std::memory_order_acq_rel);
   });
   return true;
  }
  work.images.pop_back();
 }
#endif
 return false;
}

bool Re3ConvertSingleLevelD3D11Texture(rw::Texture* texture)
{
 PreparedMipChain prepared;
 if(!prepared.Allocate(texture))return false;
 prepared.Filter(true);
 return prepared.Publish();
}
#endif

void Re3CompleteTextureMips(rw::Texture* texture){
 if(!texture || !texture->raster)return;
 auto* original=texture->raster;
 if(original->type!=rw::Raster::TEXTURE || original->width<1 || original->height<1)return;
 const int required=rw::Raster::calculateNumLevels(original->width,original->height);
 const int existing=original->getNumLevels();
 if(existing>=required){if(required>1)texture->setFilter(rw::Texture::LINEARMIPLINEAR);++statistics.complete;return;}
#ifdef RW_D3D11
 if(original->platform==rw::PLATFORM_D3D11 && original->depth==32 && existing>0){
  auto* complete=rw::Raster::create(original->width,original->height,32,rw::Raster::TEXTURE|rw::Raster::C8888|rw::Raster::MIPMAP);
  if(!complete){Failed(texture,"allocate chain");return;}
  if(complete->getNumLevels()!=required || !PopulateRgbaMips(original,complete,existing,required)){
   complete->destroy();Failed(texture,"populate RGBA mips");return;
  }
  const auto* sourceNative=PLUGINOFFSET(rw::d3d::D3dRaster,original,rw::d3d::nativeRasterOffset);
  auto* targetNative=PLUGINOFFSET(rw::d3d::D3dRaster,complete,rw::d3d::nativeRasterOffset);
  targetNative->hasAlpha=sourceNative->hasAlpha;
  texture->raster=complete;texture->setFilter(rw::Texture::LINEARMIPLINEAR);original->destroy();
  ++statistics.generated;
  return;
 }
#endif
 auto* image=ReadLevel(original,0);if(!image){Failed(texture,"decode base");return;}
 auto* complete=rw::Raster::create(original->width,original->height,32,rw::Raster::TEXTURE|rw::Raster::C8888|rw::Raster::MIPMAP);
 if(!complete){image->destroy();Failed(texture,"allocate chain");return;}
 bool okay=complete->getNumLevels()==required;
 // Keep each authored level intact after decoding; generate only missing levels.
 for(int level=0;okay && level<required;++level){
  if(level>0){
   rw::Image* next=nullptr;
   if(level<existing){
    next=ReadLevel(original,level);
   }else next=Reduce(image);
   image->destroy();image=next;if(!image){okay=false;break;}
  }
  if(!complete->lock(level,rw::Raster::LOCKWRITE|rw::Raster::LOCKNOFETCH)){okay=false;break;}
  okay=complete->setFromImage(image)!=nullptr;complete->unlock(level);
 }
 if(image)image->destroy();
 if(!okay){complete->destroy();Failed(texture,"read or upload level");return;}
#ifdef RW_D3D9
 // C8888 stores an alpha channel even for completely opaque artwork. The
 // native world renderer uses hasAlpha to choose its depth-writing pass;
 // changing it moves walls into the transparent pass and loses their depth.
 auto* sourceNative=PLUGINOFFSET(rw::d3d::D3dRaster,original,rw::d3d::nativeRasterOffset);
 auto* targetNative=PLUGINOFFSET(rw::d3d::D3dRaster,complete,rw::d3d::nativeRasterOffset);
 targetNative->hasAlpha=sourceNative->hasAlpha;
#endif
 texture->raster=complete;texture->setFilter(rw::Texture::LINEARMIPLINEAR);original->destroy();
 ++statistics.generated;
}
