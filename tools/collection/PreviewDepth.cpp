#define WITHWINDOWS
#define WITHD3D
#define NOMINMAX
#include "common.h"
#include "PreviewHost.h"
#include "../../vendor/librw/src/d3d/rwd3dimpl.h"
#include <wrl/client.h>

// Called between PlayerSkin's depth enable and restore. The frontend may be
// drawing 2D with no depth attachment, even if librw cached the camera's one.
void CollectionRenderPlayerPreview(RpClump* model)
{
    using Microsoft::WRL::ComPtr;
    auto* device = rw::d3d::d3ddevice;
    if (!device) return;
    rw::d3d::flushCache();
    ComPtr<IDirect3DSurface9> depth;
    const HRESULT attached = device->GetDepthStencilSurface(&depth);
    if (attached == D3DERR_NOTFOUND) {
        ComPtr<IDirect3DSurface9> target;
        if (FAILED(device->GetRenderTarget(0, &target))) return;
        const auto& globals = rw::d3d::d3d9Globals;
        if (target.Get() == globals.defaultRenderTarget && globals.defaultDepthSurf) {
            depth = globals.defaultDepthSurf;
        } else {
            D3DSURFACE_DESC desc{};
            if (FAILED(target->GetDesc(&desc)) ||
                FAILED(device->CreateDepthStencilSurface(desc.Width, desc.Height,
                    globals.present.AutoDepthStencilFormat, desc.MultiSampleType,
                    desc.MultiSampleQuality, TRUE, &depth, nullptr))) return;
        }
        if (FAILED(device->SetDepthStencilSurface(depth.Get()))) return;
    } else if (FAILED(attached)) {
        return;
    }

    // Clear only depth on the actual target. Keep the menu artwork and
    // reconcile the device with the requested librw state before drawing.
    if (SUCCEEDED(device->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0))) {
        device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        Re3PreviewRender(model);
    }
    if (attached == D3DERR_NOTFOUND) device->SetDepthStencilSurface(nullptr);
}
