"""Integrate optional real-time trail decay into the pinned native renderer."""

def patch_blur(source):
    def replace(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise ValueError('Pinned blur integration point differs: ' + old[:70])
        source = source.replace(old, new)

    replace('bool CPostFX::MotionBlurOn = false;', 'bool CPostFX::MotionBlurOn = true;')
    replace('#include "postfx.h"', '''#include "postfx.h"
#include "ExtendedRuntime.h"
#include "ExtendedRegistry.h"
#include "BlurTiming.hpp"
#include "ExtendedBlurShader.h"
#include <chrono>

static extended::BlurClock extendedBlurClock;
static RwTexture *extendedBlurHistoryTexture;
#ifdef RW_D3D9
static void *extendedBlurShader;
#endif
#ifdef RW_OPENGL
static rw::gl3::Shader *extendedBlurShader;
#endif
#ifdef RE3_EXTENDED_TESTING
static unsigned extendedTimedFrames, extendedLegacyFrames;
static double extendedLastBlurSeconds;
#endif''')
    replace('CPostFX::Open(RwCamera *cam)\n{', 'CPostFX::Open(RwCamera *cam)\n{\n\textendedBlurClock.Reset();')
    replace('\tpBackBuffer = RwRasterCreate(width, height, depth, rwRASTERTYPECAMERATEXTURE);', '''\tpBackBuffer = RwRasterCreate(width, height, depth, rwRASTERTYPECAMERATEXTURE);
    extendedBlurHistoryTexture = RwTextureCreate(pFrontBuffer);
    RwTextureSetFilterMode(extendedBlurHistoryTexture, rwFILTERNEAREST);
#ifdef RW_D3D9
    extendedBlurShader = rw::d3d::createPixelShader(extendedBlurBytecode);
#endif
#ifdef RW_OPENGL
    {
        using namespace rw::gl3;
#include "shaders/obj/im2d_vert.inc"
        const char *vs[] = {shaderDecl, header_vert_src, im2d_vert_src, nil};
        const char *fs[] = {shaderDecl, header_frag_src, extendedBlurFragment, nil};
        extendedBlurShader = Shader::create(vs, fs);
    }
#endif''')
    replace('CPostFX::Close(void)\n{', '''CPostFX::Close(void)
{
    if (extendedBlurHistoryTexture) {
        // The wrapper borrows pFrontBuffer; its normal texture destructor owns
        // a raster, so detach before the original raster cleanup below.
        RwTextureSetRaster(extendedBlurHistoryTexture, nil);
        RwTextureDestroy(extendedBlurHistoryTexture);
        extendedBlurHistoryTexture = nil;
    }
#ifdef RW_D3D9
    if (extendedBlurShader) rw::d3d::destroyPixelShader(extendedBlurShader);
#endif
#ifdef RW_OPENGL
    if (extendedBlurShader) extendedBlurShader->destroy();
#endif
    extendedBlurShader = nil;
    extendedBlurClock.Reset();''')
    marker='void\nCPostFX::Render(RwCamera *cam, uint32 red, uint32 green, uint32 blue, uint32 blur, int32 type, uint32 bluralpha)'
    helper='''// Floating-point weights avoid darkening from repeated 8-bit intermediate
// writes. Both source frames are copied textures, never the draw destination.
static void Re3RenderTimedBlur(int32 r, int32 g, int32 b, uint32 overlay,
                              uint32 motion, double seconds)
{
#ifdef RE3_EXTENDED_TESTING
    ++extendedTimedFrames;
    extendedLastBlurSeconds = seconds;
#endif
    const int32 tint[] = {r, g, b};
    float current[4] = {}, history[4] = {};
    for (int channel = 0; channel < 3; ++channel) {
        const auto weights = extended::TimedBlurWeights(tint[channel] / 255.0,
            overlay / 255.0, motion / 255.0, seconds);
        current[channel] = float(weights.current);
        history[channel] = float(weights.history);
    }
    for (int vertex = 0; vertex < 4; ++vertex)
        RwIm2DVertexSetIntRGBA(&Vertex[vertex], 255, 255, 255, 255);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
    RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
    RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, CPostFX::pBackBuffer);
#ifdef RW_D3D9
    rw::d3d::setTexture(1, extendedBlurHistoryTexture);
    rw::d3d::d3ddevice->SetPixelShaderConstantF(10, current, 1);
    rw::d3d::d3ddevice->SetPixelShaderConstantF(11, history, 1);
    rw::d3d::im2dOverridePS = extendedBlurShader;
#endif
#ifdef RW_OPENGL
    rw::gl3::setTexture(1, extendedBlurHistoryTexture);
    extendedBlurShader->use();
    glUniform3fv(glGetUniformLocation(extendedBlurShader->program,"u_extendedCurrent"),1,current);
    glUniform3fv(glGetUniformLocation(extendedBlurShader->program,"u_extendedHistory"),1,history);
    rw::gl3::im2dOverrideShader = extendedBlurShader;
#endif
    RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, Vertex, 4, Index, 6);
#ifdef RW_D3D9
    rw::d3d::im2dOverridePS = nil;
    rw::d3d::setTexture(1, nil);
#endif
#ifdef RW_OPENGL
    rw::gl3::im2dOverrideShader = nil;
    rw::gl3::setTexture(1, nil);
#endif
}

#ifdef RE3_EXTENDED_TESTING
#include "BlurTest.h"
#endif

'''
    replace(marker, helper + marker)
    replace('\tif(NeedBackBuffer())\n\t\tGetBackBuffer(cam);', '''    const bool timedBlur = MotionBlurOn && EffectSwitch == POSTFX_NORMAL &&
                           ExtendedEnabled(Features_FrameRateIndependentBlur) && extendedBlurShader;
    const double now = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const auto timing = extendedBlurClock.Update(now, timedBlur,
        type * 8 + EffectSwitch, TheCamera.Get_Just_Switched_Status());
    if (timing.reset) bJustInitialised = true;
    if(NeedBackBuffer() || timedBlur)
        GetBackBuffer(cam);''')
    replace('''\t\tif(MotionBlurOn){
\t\t\tif(!bJustInitialised)
\t\t\t\tRenderOverlayBlur(cam, red, green, blue, blur);
\t\t}else{''', '''\t\tif(MotionBlurOn){
            if(!bJustInitialised) {
                if(timedBlur) Re3RenderTimedBlur(red, green, blue, blur, bluralpha, timing.seconds);
                else RenderOverlayBlur(cam, red, green, blue, blur);
            }
\t\t}else{''')
    replace('\tif(MotionBlurOn)\n\t\tif(!bJustInitialised)\n\t\t\tRenderMotionBlur(cam, bluralpha);', '\tif(MotionBlurOn && !timedBlur)\n\t\tif(!bJustInitialised)\n\t\t\tRenderMotionBlur(cam, bluralpha);')
    replace('CPostFX::RenderOverlayBlur(RwCamera *cam, int32 r, int32 g, int32 b, int32 a)\n{', '''CPostFX::RenderOverlayBlur(RwCamera *cam, int32 r, int32 g, int32 b, int32 a)
{
#ifdef RE3_EXTENDED_TESTING
    ++extendedLegacyFrames;
#endif''')
    replace('\tRwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);\n\tRwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);', '''#ifdef RE3_EXTENDED_TESTING
    if (extendedBlurGpuRequested) Re3BlurGpuTest(cam);
#endif
\tRwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
\tRwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);''')
    return source
