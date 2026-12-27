#define WITHD3D
#define WITHWINDOWS
#include "common.h"
#include "UiClipHost.h"
#include <cmath>
#include <algorithm>
#include <new>
#if defined LIBRW && defined RW_D3D11
#include "../../vendor/librw/src/d3d/rwd3dimpl.h"
namespace rw {namespace d3d11 {bool re3GetScissor();void re3SetScissor(bool);}}
#endif
struct Re3UiClip::State {
#if defined LIBRW && defined RW_D3D9
 RECT rect{};rw::uint32 enabled=0;
#elif defined LIBRW && defined RW_D3D11
 D3D11_RECT rectangles[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
 UINT count=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;bool enabled=false;
#endif
};
Re3UiClip::Re3UiClip(float l,float t,float r,float b)noexcept{
 for(float value:{l,t,r,b})if(!std::isfinite(value) || std::abs(value)>32768)return;
 if(r<=l || b<=t)return;auto* saved=new(std::nothrow) State;if(!saved)return;
#if defined LIBRW && defined RW_D3D9
 if(!rw::d3d::d3ddevice){delete saved;return;}rw::d3d::getRenderState(D3DRS_SCISSORTESTENABLE,&saved->enabled);
 if(FAILED(rw::d3d::d3ddevice->GetScissorRect(&saved->rect))){delete saved;return;}
 RECT clip{LONG(std::ceil(l)),LONG(std::ceil(t)),LONG(std::floor(r)),LONG(std::floor(b))};
 if(saved->enabled){clip.left=(std::max)(clip.left,saved->rect.left);clip.top=(std::max)(clip.top,saved->rect.top);clip.right=(std::min)(clip.right,saved->rect.right);clip.bottom=(std::min)(clip.bottom,saved->rect.bottom);}
 if(clip.right<=clip.left || clip.bottom<=clip.top || FAILED(rw::d3d::d3ddevice->SetScissorRect(&clip))){delete saved;return;}
 rw::d3d::setRenderState(D3DRS_SCISSORTESTENABLE,TRUE);rw::d3d::flushCache();state=saved;
#elif defined LIBRW && defined RW_D3D11
 auto* context=rw::d3d::d3d11Globals.context;if(!context){delete saved;return;}
 saved->enabled=rw::d3d11::re3GetScissor();context->RSGetScissorRects(&saved->count,saved->rectangles);
 D3D11_RECT clip{LONG(std::ceil(l)),LONG(std::ceil(t)),LONG(std::floor(r)),LONG(std::floor(b))};
 if(saved->enabled){if(saved->count!=1){delete saved;return;}const auto& prior=saved->rectangles[0];clip.left=(std::max)(clip.left,prior.left);clip.top=(std::max)(clip.top,prior.top);clip.right=(std::min)(clip.right,prior.right);clip.bottom=(std::min)(clip.bottom,prior.bottom);}
 if(clip.right<=clip.left || clip.bottom<=clip.top){delete saved;return;}
 context->RSSetScissorRects(1,&clip);rw::d3d11::re3SetScissor(true);state=saved;
#else
 delete saved;
#endif
}
Re3UiClip::~Re3UiClip(){if(!state)return;
#if defined LIBRW && defined RW_D3D9
 if(rw::d3d::d3ddevice){rw::d3d::d3ddevice->SetScissorRect(&state->rect);rw::d3d::setRenderState(D3DRS_SCISSORTESTENABLE,state->enabled);rw::d3d::flushCache();}
#elif defined LIBRW && defined RW_D3D11
 if(auto* context=rw::d3d::d3d11Globals.context){context->RSSetScissorRects(state->count,state->rectangles);rw::d3d11::re3SetScissor(state->enabled);}
#endif
 delete state;
}
