// Included from the D3D9 PixelHost in the main camera's translation unit.
namespace BetaAO {
bool Active()
{
    return CollectionFeatures::BetaAmbientOcclusion() && WorldLighting::Ambient().radius>0.f;
}

IDirect3DTexture9* depth = nullptr;
IDirect3DSurface9* surface = nullptr;
IDirect3DPixelShader9* shader = nullptr;
IDirect3DPixelShader9* blastShader = nullptr;
IDirect3DPixelShader9* resolveShader = nullptr;
IDirect3DTexture9* mask = nullptr;
IDirect3DSurface9* target = nullptr;
UINT width = 0, height = 0;
unsigned frames = 0;
bool borrowed = false, boundForScene = false;
constexpr auto intz = static_cast<D3DFORMAT>(MAKEFOURCC('I','N','T','Z'));

void Release()
{
    if (target) target->Release();
    if (mask) mask->Release();
    if (resolveShader) resolveShader->Release();
    target = nullptr;
    mask = nullptr;
    resolveShader = nullptr;
    if (surface) surface->Release();
    if (depth) depth->Release();
    if (shader) shader->Release();
    if (blastShader) blastShader->Release();
    blastShader = nullptr;
    surface = nullptr;
    depth = nullptr;
    shader = nullptr;
    width = height = 0;
    borrowed = boundForScene = false;
}

// PixelGFX supplies an INTZ texture for the world and separate shadow cameras.
// Borrow only the world target, retaining our own COM reference until reset.
bool Prepare(const D3DSURFACE_DESC& desc, IDirect3DSurface9* shared)
{
    static auto shaderCode = RncPlugin::resolve<const DWORD*(*)(bool)>("AmbientOcclusion","Shader");
    auto* device = rw::d3d::d3ddevice;
    if (!device || desc.MultiSampleType != D3DMULTISAMPLE_NONE || !desc.Width || !desc.Height)
        return false;
    if (surface && width == desc.Width && height == desc.Height &&
        (shared ? surface == shared : !borrowed)) return true;
    Release();
    width = desc.Width;
    height = desc.Height;
    if (shared) {
        if (desc.Format != intz ||
            FAILED(shared->GetContainer(__uuidof(IDirect3DTexture9), reinterpret_cast<void**>(&depth)))) {
            Release();
            return false;
        }
        borrowed = true;
        surface = shared;
        surface->AddRef();
    } else if (FAILED(device->CreateTexture(width, height, 1, D3DUSAGE_DEPTHSTENCIL,
        intz, D3DPOOL_DEFAULT, &depth, nullptr)) || FAILED(depth->GetSurfaceLevel(0, &surface))) {
        Release();
        return false;
    }
    // A standalone explosion light still needs depth when the AO plugin is absent.
    if (!shaderCode) return !Active();
    if (FAILED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET,
            D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &mask, nullptr)) ||
        FAILED(mask->GetSurfaceLevel(0, &target)) ||
        FAILED(device->CreatePixelShader(shaderCode(false), &shader)) ||
        FAILED(device->CreatePixelShader(shaderCode(true), &resolveShader))) {
        Release();
        return false;
    }
    return true;
}

bool Supported()
{
    if (WorldLighting::Ambient().radius<=0.f) return false;
    if (!RncPlugin::available(CollectionFeatures::FeatureOwner("BetaAmbientOcclusion"))) return false;
    // Pause menus can have no active depth surface. Check the actual colour
    // target sample count without mutating the saved switch or binding a camera.
    auto* device = rw::d3d::d3ddevice;
    IDirect3DSurface9* color = nullptr;
    if (!Scene.camera || !device || FAILED(device->GetRenderTarget(0, &color))) return false;
    D3DSURFACE_DESC desc{};
    const auto hr = color->GetDesc(&desc);
    color->Release();
    if (FAILED(hr) || desc.MultiSampleType != D3DMULTISAMPLE_NONE) return false;
    return (surface && width == desc.Width && height == desc.Height) || Prepare(desc, nullptr);
}

void* Depth(rw::Camera* camera, void* native, void* selected = nullptr)
{
    if (!selected) selected = native;
    if (!camera || camera != Scene.camera || !native) return selected;
    boundForScene = false;
    const bool flash = BetaPress::count && BetaPress::Blast();
    if ((!Active() && !flash) || camera->projection != rw::Camera::PERSPECTIVE)
        return selected;
    auto* candidate = static_cast<IDirect3DSurface9*>(selected);
    D3DSURFACE_DESC desc{};
    if (FAILED(candidate->GetDesc(&desc)) || !Prepare(desc, selected == native ? nullptr : candidate))
        return selected;
    boundForScene = true;
    return surface;
}

void Render()
{
    const bool ao = Active();
    const bool flash = BetaPress::count && BetaPress::Blast();
    if (!boundForScene || (!ao && !flash) || !surface || !Scene.camera) return;
    boundForScene = false;
    auto* d = rw::d3d::d3ddevice;
    if (!d) return;
    rw::d3d::flushCache();
    IDirect3DStateBlock9* state = nullptr;
    if (FAILED(d->CreateStateBlock(D3DSBT_ALL, &state))) return;
    IDirect3DSurface9* color = nullptr;
    if (FAILED(d->GetRenderTarget(0, &color))) { state->Release(); return; }
    // Late effects can restore a different depth surface. Sample the one
    // selected for this world frame and restore the exact incoming binding.
    IDirect3DSurface9* current = nullptr;
    const auto getDepth = d->GetDepthStencilSurface(&current);
    D3DSURFACE_DESC desc{};
    if ((SUCCEEDED(getDepth) || getDepth == D3DERR_NOTFOUND) &&
        SUCCEEDED(color->GetDesc(&desc)) && desc.Width == width && desc.Height == height &&
        SUCCEEDED(d->SetDepthStencilSurface(nullptr))) {
        const float w = float(width), h = float(height);
        const float constants[] = {
            1.f / w, 1.f / h, Scene.camera->nearPlane, Scene.camera->farPlane,
            Scene.camera->viewWindow.x, Scene.camera->viewWindow.y, WorldLighting::Ambient().radius, WorldLighting::Ambient().strength
        };
        struct Vertex { float x, y, z, rhw, u, v; };
        const Vertex vertices[] = {
            {-.5f, -.5f, 0, 1, 0, 0}, {w-.5f, -.5f, 0, 1, 1, 0},
            {-.5f, h-.5f, 0, 1, 0, 1}, {w-.5f, h-.5f, 0, 1, 1, 1}
        };
        d->SetVertexShader(nullptr);
        d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        d->SetPixelShaderConstantF(0, constants, 2);
        for (DWORD i = 0; i < 2; ++i) {
            d->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            d->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
            d->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
            d->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_POINT);
            d->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
            d->SetSamplerState(i, D3DSAMP_SRGBTEXTURE, FALSE);
        }
        d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
        d->SetRenderState(D3DRS_ZENABLE, FALSE);
        d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        d->SetRenderState(D3DRS_LIGHTING, FALSE);
        d->SetRenderState(D3DRS_FOGENABLE, FALSE);
        d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        d->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        d->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
        d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
        d->SetRenderState(D3DRS_COLORWRITEENABLE, 7);
        if (ao && SUCCEEDED(d->SetRenderTarget(0, target))) {
            const bool ready = SUCCEEDED(d->SetPixelShader(shader)) &&
                SUCCEEDED(d->SetTexture(0, depth)) &&
                SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(Vertex)));
            if (SUCCEEDED(d->SetRenderTarget(0, color)) && ready &&
                SUCCEEDED(d->SetPixelShader(resolveShader)) && SUCCEEDED(d->SetTexture(1, mask))) {
                d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                if (SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(Vertex))))
                    ++frames;
            }
            d->SetTexture(1, nullptr);
        }
        // The view matrix already includes the projection scale and offset.
        // Match the metric position reconstruction in the depth shader.
        if (flash && SUCCEEDED(d->SetRenderTarget(0, color))) {
            static auto blastCode=RncPlugin::resolve<const DWORD*(*)()>("BlastLight","Shader");
            if (!blastShader && blastCode) d->CreatePixelShader(blastCode(), &blastShader);
            float lights[4][4]{};
            for (unsigned i=0; i<BetaPress::count; ++i) {
                const auto &f=BetaPress::flashes[i];
                const auto v=TheCamera.m_viewMatrix * CVector(f.x,f.y,f.z);
                lights[i][0]=(2.f*v.x-v.z)*Scene.camera->viewWindow.x;
                lights[i][1]=(2.f*v.y-v.z)*Scene.camera->viewWindow.y;
                lights[i][2]=v.z;
                lights[i][3]=f.strength;
            }
            if (blastShader && SUCCEEDED(d->SetPixelShader(blastShader)) &&
                SUCCEEDED(d->SetPixelShaderConstantF(2,lights[0],4)) &&
                SUCCEEDED(d->SetTexture(0,depth))) {
                d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
                d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);
                d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE);
                d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,vertices,sizeof(Vertex));
            }
        }
        d->SetTexture(0, nullptr);
        d->SetDepthStencilSurface(current);
        state->Apply();
    }
    if (current) current->Release();
    color->Release();
    state->Release();
}
}
