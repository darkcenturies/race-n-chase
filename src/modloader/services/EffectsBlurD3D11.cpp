#define WITHD3D
#include "common.h"
#include "EffectsHost.h"
#ifdef RW_D3D11
#include "../../vendor/librw/src/d3d/rwd3dimpl.h"
#include <d3dcompiler.h>
#include <new>
namespace rw {namespace d3d11 {extern void* re3Im2dPixelShader;}}
namespace {
struct Shader {ID3D11PixelShader* shader=nullptr;ID3D11Buffer* constants=nullptr;};
void* previousShader=nullptr;
ID3D11Buffer* previousConstants=nullptr;
bool bound=false;
const char source[]=R"(
Texture2D currentFrame : register(t0);
Texture2D previousFrame : register(t1);
SamplerState currentSampler : register(s0);
SamplerState previousSampler : register(s1);
cbuffer BlendWeights : register(b4) {float4 currentWeight;float4 historyWeight;};
struct PSIn {float4 position:SV_POSITION;float4 color:COLOR0;float2 uv:TEXCOORD0;};
float4 main(PSIn input):SV_Target {
 return float4(currentFrame.Sample(currentSampler,input.uv).rgb*currentWeight.rgb+
               previousFrame.Sample(previousSampler,input.uv).rgb*historyWeight.rgb,1);
})";
}
void* Re3EffectsD3D11BlurCreate(){
    auto* device=rw::d3d::d3d11Globals.d3ddevice;if(!device)return nullptr;
    ID3DBlob* code=nullptr;ID3DBlob* errors=nullptr;
    const HRESULT result=D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"main","ps_4_0",0,0,&code,&errors);
    if(errors)errors->Release();if(FAILED(result) || !code)return nullptr;
    auto* value=new(std::nothrow) Shader;
    if(!value){code->Release();return nullptr;}
    HRESULT created=device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&value->shader);code->Release();
    D3D11_BUFFER_DESC description{};description.ByteWidth=sizeof(float)*8;description.Usage=D3D11_USAGE_DEFAULT;description.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    if(SUCCEEDED(created))created=device->CreateBuffer(&description,nullptr,&value->constants);
    if(FAILED(created)){Re3EffectsD3D11BlurDestroy(value);return nullptr;}return value;
}
void Re3EffectsD3D11BlurDestroy(void* opaque){
    if(bound)Re3EffectsD3D11BlurUnbind();auto* value=static_cast<Shader*>(opaque);if(!value)return;
    if(value->shader){rw::d3d11::clearPixelShader(value->shader);value->shader->Release();}
    if(value->constants)value->constants->Release();delete value;
}
void Re3EffectsD3D11BlurBind(void* opaque,const float* current,const float* history){
    auto* value=static_cast<Shader*>(opaque);auto* context=rw::d3d::d3d11Globals.context;if(!value || !context || bound)return;
    float data[8];for(int i=0;i<4;++i){data[i]=current[i];data[i+4]=history[i];}
    previousShader=rw::d3d11::re3Im2dPixelShader;context->PSGetConstantBuffers(4,1,&previousConstants);
    context->UpdateSubresource(value->constants,0,nullptr,data,0,0);context->PSSetConstantBuffers(4,1,&value->constants);
    rw::d3d11::re3Im2dPixelShader=value->shader;bound=true;
}
void Re3EffectsD3D11BlurUnbind(){
    if(!bound)return;auto* context=rw::d3d::d3d11Globals.context;
    rw::d3d11::re3Im2dPixelShader=previousShader;previousShader=nullptr;
    if(context)context->PSSetConstantBuffers(4,1,&previousConstants);
    if(previousConstants)previousConstants->Release();previousConstants=nullptr;bound=false;
}
#endif
