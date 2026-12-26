"""Route the native flat and wavy water passes through the optional parametric shader."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def replace(source, marker, replacement):
    if source.count(marker) != 1:
        raise ValueError(f'Pinned water render site changed: {marker!r}')
    return source.replace(marker, replacement)


def patch_buoyancy(source):
    # Keep mission, camera, pickup and flat-level queries on native semantics.
    source = replace(source, b'#include "WaterLevel.h"',
                     b'#include "WaterLevel.h"\n#include "ParametricWaterHost.h"')
    source = replace(source, b'if(!CWaterLevel::GetWaterLevel(phys->GetPosition(),',
                     b'const auto& origin = phys->GetPosition();\n\tif(!Re3WaterBuoyancyLevel(origin.x, origin.y, origin.z,')
    return replace(source, b'CWaterLevel::GetWaterLevel(xWaterLevel.x',
                   b'Re3WaterBuoyancyLevel(xWaterLevel.x')


def patch_boat(source):
    source = replace(source, b'#include "WaterLevel.h"',
                     b'#include "WaterLevel.h"\n#include "ParametricWaterHost.h"')
    source = replace(source, b'CWaterLevel::GetWaterLevel(propellerWorld, &waterLevel, true);\n'
                     b'\t\t\tif(propellerWorld.z-0.5f < waterLevel)',
                     b'if(Re3WaterBuoyancyLevel(propellerWorld.x, propellerWorld.y, propellerWorld.z, &waterLevel, true) &&\n'
                     b'\t\t\t   propellerWorld.z-0.5f < waterLevel)')
    spray = b'CWaterLevel::GetWaterLevel(pos, &pos.z, true);'
    if source.count(spray) != 2:
        raise ValueError('Pinned port and starboard spray sites changed')
    return source.replace(spray, b'Re3WaterBuoyancyLevel(pos.x, pos.y, pos.z, &pos.z, true);')


def patch(files, native_d3d9):
    for name in ('ParametricWaterHost.h', 'ParametricWaterHost.cpp'):
        files['src/extras/'+name] = (ROOT/'src/mod_api'/name).read_bytes()
    files['vendor/librw/src/WaterWaveSpectrum.h'] = (ROOT/'src/source/WaterWaveSpectrum.h').read_bytes()
    if native_d3d9:
        files['src/extras/ParametricWaterShaders.h'] = (ROOT/'src/source/ParametricWaterShaders.h').read_bytes()

    path = 'src/renderer/Coronas.h'
    files[path] = replace(files[path], b'\tstatic void RenderReflections(void);',
                          b'\tstatic void RenderReflections(void);\n'
                          b'\tstatic const CRegisteredCorona* GetWaterReflectionCoronas() { return aCoronas; }')

    path = 'src/renderer/WaterLevel.cpp'
    source = files[path]
    if not native_d3d9:
        marker = b'\tCreateWavyAtomic();'
        source = replace(source, marker, marker + b'\n    Re3WaterPrepareSurface();')
    source = replace(source, b'CWaterLevel::Shutdown()\n{', b'CWaterLevel::Shutdown()\n{\n    Re3WaterShutdown();')
    source = replace(source, b'= _GetWavyDrawDist();', b'= Re3WaterWaveDrawDistance(_GetWavyDrawDist());')
    opaque = b'RwRenderStateSet(rwRENDERSTATEDESTBLEND,     (void *)rwBLENDZERO);'
    source = replace(source, opaque, opaque + b'\n    Re3WaterSurfaceScope waterSurface(color,WATER_Z_OFFSET);')
    flush = b'RenderAndEmptyRenderBuffer();\n\t\n\tCVector cur_pos'
    source = replace(source, flush, b'RenderAndEmptyRenderBuffer();\n    waterSurface.End();\n\t\n\tCVector cur_pos')
    native = b'RpAtomicRender(atomic);'
    source = replace(source, native, b'if(!Re3WaterDrawGrid(geomPreLights,fX,fY,fZ))\n            ' + native)
    native = b'RpAtomicRender(ms_pWavyAtomic);'
    source = replace(source, native, b'''auto* waterGeometry = RpAtomicGetGeometry(ms_pWavyAtomic);
        if(!Re3WaterDrawGrid(RpGeometryGetPreLightColors(waterGeometry),fX,fY,fZ))
            RpAtomicRender(ms_pWavyAtomic);''')
    common = b'#include "common.h"'
    files[path] = replace(source, common, common + b'\n#include "ParametricWaterHost.h"')

    path = 'src/core/main.cpp'
    source = replace(files[path], common, common + b'\n#include "ParametricWaterHost.h"')
    scene_start = b'void\nRenderScene(void)\n{'
    source = replace(source, scene_start, scene_start + b'\n    Re3WaterCaptureEnvironment();')
    # The original sky leaves some clear-colour pixels untouched. Water
    # transparency requires a defined background on every frame.
    for colour in (b'&TopColor.rwRGBA', b'&gColourTop'):
        clear = b'RwCameraClear(Scene.camera, ' + colour + b', CLEARMODE);'
        source = source.replace(clear, clear.replace(b'CLEARMODE',
            b'CLEARMODE | (Re3WaterPrepareSurface() ? rwCAMERACLEARIMAGE : 0)'), 1)
    sky = b'\tCClouds::Render();\n\tDoRWRenderHorizon();'
    if source.count(sky) != 2:
        raise ValueError('Pinned water sky render sites changed')
    source = source.replace(sky, sky + b'\n    Re3WaterCaptureSky();')
    files[path] = source
    if not native_d3d9:
        return

    before_opaque = b'if(gbRenderWater)\n\tCRenderer::RenderWater();'
    source = replace(source, before_opaque, b'''const bool waterAfterOpaque = gbRenderWater && Re3WaterPrepareSurface();
if(gbRenderWater && !waterAfterOpaque)
\tCRenderer::RenderWater();''')
    surface_end = b'\tRe3PixelSurface();\n}\n\nvoid\nRenderScene_new'
    files[path] = replace(source, surface_end, b'''\tRe3PixelSurface();
\t// Blend the shallow surface over terrain already drawn into the scene.
\tif(waterAfterOpaque)
\t\tCRenderer::RenderWater();
}

void
RenderScene_new''')

    path = 'vendor/librw/src/d3d/d3dimmed.cpp'
    source = files[path]
    marker = b'static IDirect3DVertexDeclaration9 *im2ddecl;'
    source = replace(source, marker, b'void* parametricWaterVS = nullptr;\nvoid* parametricWaterPS = nullptr;\n' + marker)
    index = source.index(b'im3DTransform(void *vertices,')
    tail = source[index:]
    tail = replace(tail, b'setVertexShader(default_amb_VS);',
                   b'setVertexShader(parametricWaterVS ? parametricWaterVS : default_amb_VS);')
    index_draw = tail.index(b'im3DRenderIndexedPrimitive(PrimitiveType')
    before, after = tail[:index_draw], tail[index_draw:]
    marker = b'if(engine->device.getRenderState(TEXTURERASTER))\n\t\tsetPixelShader(default_tex_PS);'
    after = replace(after, marker, b'if(parametricWaterPS)\n\t\tsetPixelShader(parametricWaterPS);\n\telse ' + marker)
    files[path] = source[:index] + before + after
