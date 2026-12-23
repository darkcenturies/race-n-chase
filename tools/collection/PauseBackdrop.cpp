#define WITHWINDOWS
#define WITHD3D
#define NOMINMAX
#include "common.h"
#include "PauseBackdrop.h"
#include "CollectionFeatures.h"
#include "Frontend.h"
#include "Sprite2d.h"
#include <wrl/client.h>
#include <algorithm>

namespace FusionOptions {
signed char menuRate = 1, subtitleSize = 2, fieldOfView = 2, lockStation = 0;

int MenuLimit()
{
    const int limits[] = {0, 60, 90, 120, 144};
    return CollectionFeatures::FusionFixes() ? limits[menuRate] : 0;
}

float Scale(signed char value)
{
    return CollectionFeatures::FusionFixes() ? 1.0f + (value - 2) * 0.1f : 1.0f;
}
}

namespace PauseBackdrop {
using Microsoft::WRL::ComPtr;
signed char blur = 1;

namespace {
CSprite2d frozen;
bool attempted;

bool Active()
{
    const auto& menu = FrontEndMenuManager;
    return menu.m_bMenuActive && !menu.m_bGameNotLoaded && !menu.m_bSaveMenuActive &&
           !menu.m_bRenderGameInMenu && !CollectionFeatures::BetaPause() &&
           CollectionFeatures::FusionFixes() && blur &&
           !(CollectionFeatures::Enabled("GTA_COLLECTION_NATIVE_GTA2000") && CollectionFeatures::GtaMenu());
}

// Average a short radial trail at low resolution, then let the frontend
// sampler smooth the result. The HUD and menu are drawn after this pass.
void Filter(const D3DLOCKED_RECT& input, RwRaster* raster, uint8* output)
{
    const int w = raster->width, h = raster->height;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned channels[3] = {};
            for (int i = 0; i < 21; ++i) {
                int sx = x + (w / 2 - x) * i / 160;
                int sy = y + (h / 2 - y) * i / 160;
                const auto* pixel = static_cast<const uint8*>(input.pBits) + sy * input.Pitch + sx * 4;
                for (int c = 0; c < 3; ++c) channels[c] += pixel[c];
            }
            auto* dst = output + y * raster->stride + x * 4;
            for (int c = 0; c < 3; ++c) dst[c] = uint8(channels[c] / 21);
            dst[3] = 255;
        }
    }
}

void CopyScene(IDirect3DDevice9& device)
{
    ComPtr<IDirect3DSurface9> source, resolved, scaled, cpu;
    D3DSURFACE_DESC desc{};
    if (FAILED(device.GetRenderTarget(0, &source)) || FAILED(source->GetDesc(&desc))) return;
    if (desc.Format != D3DFMT_X8R8G8B8 && desc.Format != D3DFMT_A8R8G8B8) return;
    if (desc.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (FAILED(device.CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE,
                                              0, FALSE, &resolved, nullptr)) ||
            FAILED(device.StretchRect(source.Get(), nullptr, resolved.Get(), nullptr, D3DTEXF_NONE))) return;
        source = resolved;
    }
    const UINT h = 320, w = std::clamp(desc.Width * h / desc.Height, 64u, 1280u);
    if (FAILED(device.CreateRenderTarget(w, h, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &scaled, nullptr)) ||
        FAILED(device.StretchRect(source.Get(), nullptr, scaled.Get(), nullptr, D3DTEXF_LINEAR)) ||
        FAILED(device.CreateOffscreenPlainSurface(w, h, desc.Format, D3DPOOL_SYSTEMMEM, &cpu, nullptr)) ||
        FAILED(device.GetRenderTargetData(scaled.Get(), cpu.Get()))) return;

    D3DLOCKED_RECT input{};
    if (FAILED(cpu->LockRect(&input, nullptr, D3DLOCK_READONLY))) return;
    auto* raster = RwRasterCreate(w, h, 32, rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
    if (raster) {
        if (auto* out = RwRasterLock(raster, 0, rwRASTERLOCKWRITE | rwRASTERLOCKNOFETCH)) {
            Filter(input, raster, out);
            RwRasterUnlock(raster);
            frozen.m_pTexture = RwTextureCreate(raster);
        }
        if (!frozen.m_pTexture) RwRasterDestroy(raster);
    }
    cpu->UnlockRect();
}
}

void Release()
{
    frozen.Delete();
    attempted = false;
}

bool NeedsScene()
{
    if (!Active()) {
        if (attempted) Release();
        return false;
    }
    return !attempted;
}

void Capture()
{
    attempted = true;
    auto* device = rw::d3d::d3ddevice;
    if (device && SUCCEEDED(device->EndScene())) {
        CopyScene(*device);
        device->BeginScene();
    }
}

bool Visible()
{
    return Active() && frozen.m_pTexture;
}

bool Draw()
{
    if (!Visible()) return false;
    RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
    RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
    RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSCLAMP);
    frozen.Draw(CRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT), CRGBA(105, 105, 105, 255));
    return true;
}
}
