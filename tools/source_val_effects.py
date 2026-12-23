"""Copied weather/light policy and native renderer primitives for campaign.val.

Pinned generator sites preserve the original authored behaviour. Service calls
replace all settings and numerical policy; renderer resources remain native.
"""
from pathlib import Path,PurePosixPath
from tools.source_graphics_tweaks import one,patch_graphics_tweaks,patch_graphics_fog
from tools.source_alpha_lighting import patch_alpha_lighting,patch_alpha_matfx

ROOT=Path(__file__).resolve().parents[1]

def names(source):
    source=source.replace('#include "GraphicsTweaks.h"','#include "EffectsHost.h"')
    source=source.replace('#include "AlphaLighting.h"','#include "EffectsHost.h"')
    for before,after in (
        ('gta2k::AlphaWeatherFrame','Re3EffectsWeather'),
        ('gta2k::AlphaLight','Re3LightKind'),
        ('Gta2kAlphaLightScope','Re3EffectsLightScope'),
        ('Gta2kAlphaLightClass','Re3EffectsLightClass'),
        ('Gta2kAlpha','Re3EffectsAlpha'),('Gta2kGraphics','Re3EffectsGraphics'),
        ('Gta2kForAllTextures','Re3ForAllTextures')):
        source=source.replace(before,after)
    return source


def patch(files):
    for name in ('EffectsHost.h','EffectsHost.cpp','EffectsService.h','EffectsBlurD3D11.cpp'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    graphics={'Timecycle.cpp','Lights.cpp','TexRead.cpp','TxdStore.h','TxdStore.cpp','Game.cpp'}
    lighting={'Coronas.cpp','TrafficLights.cpp','Automobile.cpp','Entity.cpp','PointLights.cpp','Shadows.cpp','Timecycle.cpp','Lights.cpp','custompipes_d3d9.cpp','custompipes_gl.cpp'}
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        if not path.startswith('src/') or name not in graphics|lighting:continue
        source=data.decode('latin1')
        if name in graphics:source=patch_graphics_tweaks(name,source)
        if name in lighting:source=patch_alpha_lighting(name,source)
        source=names(source)
        if name=='Automobile.cpp':
            source=one(source,'float size = 0.35f * (1.0f - behindness);','float size = Re3EffectsHeadlightSize(1.0f-behindness,true);')
            if source.count(', 0.4f, 45.0f*TheCamera.LODDistMultiplier,')!=4:raise ValueError('Headlight size sites differ')
            source=source.replace(', 0.4f, 45.0f*TheCamera.LODDistMultiplier,',', Re3EffectsHeadlightSize(1.2f,false), 45.0f*TheCamera.LODDistMultiplier,')
            source=one(source,'CAutomobile::Render(void)\n{','CAutomobile::Render(void)\n{\n    Re3EffectsVehicleScope effectVehicleScope(this);')
        if name=='Entity.cpp':
            source=one(source,'CEntity::Render(void)\n{','CEntity::Render(void)\n{\n    Re3EffectsVehicleScope effectVehicleScope(this);')
        files[path]=source.encode('latin1')
    _blur(files)


def library(files,renderer):
    """After the selected librw import and D3D11 native integration."""
    if renderer=='d3d9':
        path='vendor/librw/src/d3d/d3ddevice.cpp'
        files[path]=patch_graphics_fog(files[path].decode('latin1')).encode('latin1')
        path='vendor/librw/src/d3d/d3d9matfx.cpp'
        files[path]=names(patch_alpha_matfx(files[path].decode('latin1'))).encode('latin1')
    # D3D11 integration already supplies the native fog override. Its stock
    # MatFX pipeline uses the same authored coefficient through a value hook.
    elif renderer=='d3d11':
        path='vendor/librw/src/d3d/d3d11matfx.cpp'
        source=files[path].decode('latin1')
        source='extern float Re3EffectsAlphaVehicleEnv(float);\nextern float Re3EffectsAlphaVehicleFallbackReflection();\nextern void* Re3EffectsAlphaVehicleTexture();\nextern void* Re3EffectsAlphaVehicleFrame();\n'+source
        source=one(source,'fxparams.shininess = env->coefficient;','fxparams.shininess = Re3EffectsAlphaVehicleEnv(env->coefficient);')
        source=one(source,'\t\t\t\tif( matfx == nil )\n\t\t\t\t\tmatfxRender_Default( header, inst, lightBits );','''                Texture* environment=(Texture*)Re3EffectsAlphaVehicleTexture();
                if(normals && m->surfaceProps.specular>0 && environment && (matfx==nil || matfx->type==MatFX::NOTHING)){
                    MatFX::Env env{};env.frame=(Frame*)Re3EffectsAlphaVehicleFrame();env.tex=environment;
                    env.coefficient=m->surfaceProps.specular*.5f*Re3EffectsAlphaVehicleFallbackReflection();
                    matfxRender_EnvMap(header,inst,lightBits,&env);
                }else if(matfx==nil)matfxRender_Default(header,inst,lightBits);''')
        files[path]=source.encode('latin1')
        path='vendor/librw/src/d3d/d3d11device.cpp'
        source=files[path].decode('latin1')
        source=one(source,'static ID3D11PixelShader* im2dPS;','static ID3D11PixelShader* im2dPS;\n        void* re3Im2dPixelShader=nullptr;')
        source=one(source,'!setPixelShader( im2dPS )','!setPixelShader(re3Im2dPixelShader?re3Im2dPixelShader:im2dPS)')
        files[path]=source.encode('latin1')


def _blur(files):
    from tools.patch_blur import patch_blur
    from tools.source_settings_menu import patch_settings_menu
    path='src/extras/postfx.cpp'
    source=patch_settings_menu('postfx.cpp',patch_blur(files[path].decode('latin1')))
    # Defaults are selected by the loaded capability before native persisted
    # preferences are read, preserving Extended defaults with no campaign.
    source=one(source,'bool CPostFX::MotionBlurOn = true;','bool CPostFX::MotionBlurOn = false;')
    source=one(source,'int CPostFX::EffectSwitch = POSTFX_OFF;','int CPostFX::EffectSwitch = POSTFX_NORMAL;')
    source=source.replace('#include "GameplayBlur.h"','#include "EffectsHost.h"')
    source=source.replace('#include "ExtendedRuntime.h"','').replace('#include "ExtendedRegistry.h"','').replace('#include "BlurTiming.hpp"','')
    source=source.replace('static extended::BlurClock extendedBlurClock;','')
    source=source.replace('extendedBlurClock.Reset()','Re3EffectsBlurReset()')
    source=source.replace('extendedBlurClock.Update(','Re3EffectsBlurUpdate(')
    source=source.replace('extended::TimedBlurWeights(','Re3EffectsBlurWeightsFor(')
    source=source.replace('ExtendedEnabled(Features_FrameRateIndependentBlur)','Re3EffectsTimedBlur()')
    source=source.replace('Gta2kGameplayBlur','Re3EffectsSetting(RE3_EFFECT_GAMEPLAY_BLUR)')
    # Native floating-point two-texture primitive on both maintained renderers.
    source=one(source,'#ifdef RW_D3D9\nstatic void *extendedBlurShader;', '#if defined(RW_D3D9) || defined(RW_D3D11)\nstatic void *extendedBlurShader;')
    source=one(source,'extendedBlurShader = rw::d3d::createPixelShader(extendedBlurBytecode);\n#endif',
        'extendedBlurShader = rw::d3d::createPixelShader(extendedBlurBytecode);\n#endif\n#ifdef RW_D3D11\n    extendedBlurShader=Re3EffectsD3D11BlurCreate();\n#endif')
    source=one(source,'if (extendedBlurShader) rw::d3d::destroyPixelShader(extendedBlurShader);\n#endif',
        'if (extendedBlurShader) rw::d3d::destroyPixelShader(extendedBlurShader);\n#endif\n#ifdef RW_D3D11\n    if(extendedBlurShader)Re3EffectsD3D11BlurDestroy(extendedBlurShader);\n#endif')
    source=one(source,'rw::d3d::im2dOverridePS = extendedBlurShader;\n#endif',
        'rw::d3d::im2dOverridePS = extendedBlurShader;\n#endif\n#ifdef RW_D3D11\n    rw::d3d11::setTexture(1,extendedBlurHistoryTexture);\n    Re3EffectsD3D11BlurBind(extendedBlurShader,current,history);\n#endif')
    source=one(source,'rw::d3d::setTexture(1, nil);\n#endif',
        'rw::d3d::setTexture(1, nil);\n#endif\n#ifdef RW_D3D11\n    Re3EffectsD3D11BlurUnbind();\n    rw::d3d11::setTexture(1,nil);\n#endif')
    files[path]=source.encode('latin1')
    files['src/extras/ExtendedBlurShader.h']=(ROOT/'src/ExtendedBlurShader.h').read_bytes()
    path='src/core/Camera.cpp'
    source=patch_settings_menu('Camera.cpp',files[path].decode('latin1'))
    source=source.replace('#include "GameplayBlur.h"','#include "EffectsHost.h"')
    source=source.replace('Gta2kGameplayBlur','Re3EffectsSetting(RE3_EFFECT_GAMEPLAY_BLUR)')
    source=one(source,'gta2k::GameplayBlurAlpha(m_imotionBlurAddAlpha,\n            Re3EffectsSetting(RE3_EFFECT_GAMEPLAY_BLUR),','Re3EffectsBlurAlpha(m_imotionBlurAddAlpha,')
    files[path]=source.encode('latin1')
    path='src/core/Frontend.cpp'
    source='#include "EffectsHost.h"\n'+files[path].decode('latin1')
    source=one(source,'CMenuManager::LoadSettings()\n{','CMenuManager::LoadSettings()\n{\n    Re3EffectsPostDefaults();')
    files[path]=source.encode('latin1')
