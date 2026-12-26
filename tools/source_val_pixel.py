"""Bind native D3D9 lifetime and scene primitives to optional PixelGFX.val."""
from pathlib import Path
def one(text,old,new):
    if text.count(old)!=1:raise ValueError('Pinned PixelGFX host insertion differs: '+old[:80])
    return text.replace(old,new)

def patch_weather(files):
    for name, anchor, replacement in (
        ("Weather", "void CWeather::RenderRainStreaks(void)\n{",
         "void CWeather::RenderRainStreaks(void)\n{\n\tif(Re3PixelRain())return;"),
        ("Particle", "bool canDraw = true;", "bool canDraw = i != PARTICLE_RAINDROP_2D || !Re3PixelRain();"),
        ("PointLights", "fogginess = aLights[i].fogType == FOG_NORMAL ? CWeather::Foggyness : 1.0f;",
         "if(Re3PixelFog() && aLights[i].fogType == FOG_NORMAL)continue;\n\t\t"
         "fogginess = aLights[i].fogType == FOG_NORMAL ? CWeather::Foggyness : 1.0f;"),
    ):
        path = f"src/renderer/{name}.cpp"
        text = one(files[path].decode("latin1"), anchor, replacement)
        files[path] = ('#include "PixelHost.h"\n' + text).encode("latin1")
    path = "vendor/librw/src/d3d/d3ddevice.cpp"
    files[path] = patch_distance_fog(files[path].decode("latin1")).encode("latin1")


def patch_distance_fog(text):
    text = one(text, "D3dShaderState d3dShaderState;", """D3dShaderState d3dShaderState;
static bool pixelWeatherFog;
void setPixelWeatherFog(bool enabled)
{
    if(pixelWeatherFog != enabled) d3dShaderState.fogDirty = true;
    pixelWeatherFog = enabled;
}""")
    text = one(text, "d3ddevice->SetVertexShaderConstantF(VSLOC_fogData, (float*)&d3dShaderState.fogData, 1);",
               "auto fog = d3dShaderState.fogData;\n\t\tif(pixelWeatherFog) fog.disable = 1.0f;\n"
               "\t\td3ddevice->SetVertexShaderConstantF(VSLOC_fogData, (float*)&fog, 1);")
    return text


def patch(files,native_d3d9=True):
    name='src/renderer/Rubbish.cpp';text=files[name].decode('latin1')
    text=one(text,'\t\t\t\tint v = TempBufferVerticesStored;',
        '\t\t\t\tuint8 red=255,green=255,blue=255;\n\t\t\t\tRe3PixelLitterColour(pos,red,green,blue);\n\t\t\t\tint v = TempBufferVerticesStored;')
    if text.count('255, 255, 255, alpha')!=4:raise ValueError('Pinned litter vertices differ')
    files[name]=('#include "PixelHost.h"\n'+text.replace('255, 255, 255, alpha','red, green, blue, alpha')).encode('latin1')
    # One 2DFX corona identity, size, colour and fade distance across streaming.
    # The old distant pass invented a second larger sprite (even for size=0
    # road-light samples), with a separate night alpha and an abrupt hand-off.
    name='src/renderer/Coronas.h'
    files[name]+=b'\nclass CEntity;\nfloat Re3FixtureCoronaRange(CEntity*,float,const CVector&);\n'
    name='src/renderer/Coronas.cpp';text=files[name].decode('latin1')
    text=one(text,'if(CTimeCycle::GetSunDirection().z > -0.2f){','if(!Re3PixelSkyBodies() && CTimeCycle::GetSunDirection().z > -0.2f){')
    # Remove already registered legacy sun halos immediately when enabling the
    # sky pass, including their fade-out frames over opaque pedestrians.
    text=one(text,'CCoronas::DoSunAndMoon(void)\n{','CCoronas::DoSunAndMoon(void)\n{\n    if(Re3PixelSkyBodies())for(auto& corona:aCoronas)if(corona.id==SUN_CORE || corona.id==SUN_CORONA){corona.id=0;corona.alpha=0;corona.fadeAlpha=0;}')
    classification='\tconst char* alphaName=CModelInfo::GetModelInfo(GetModelIndex())->GetModelName();\n\tconst bool alphaStreet=!strncmp(alphaName,"streetlamp",10) || !strncmp(alphaName,"Streetlamp",10) || !strncmp(alphaName,"lamppost",8) || !strncmp(alphaName,"lampost",7);\n\tRe3EffectsLightScope alphaScope(alphaStreet?Re3LightKind::Street:Re3LightKind::World);'
    text=one(text,classification,'\tRe3EffectsLightScope alphaScope(Re3EffectsFixtureLightKind(this));')
    helper=r'''
float Re3FixtureCoronaRange(CEntity* entity,float authored,const CVector& position)
{
#ifdef EX_DISTANT_LIGHTS
    if(!bEnableDistantLights || !(entity->IsBuilding() || entity->IsDummy()) ||
       position.z<0 || position.z>1030)return authored;
    if(entity->IsBuilding())switch(entity->GetModelIndex()){
    case 1233:case 1259:case 1258:case 2802:case 2174:case 1241:case 1459:
    case 2173:case 2172:case 1244:case 412:case 1243:case 1550:case 2249:
    case 290:case 533:case 923:return authored;
    }
    return Max(authored,Min(CTimeCycle::GetFarClip(),1650.f));
#else
    return authored;
#endif
}
'''
    text=one(text,'struct FlareDef',helper+'\nstruct FlareDef')
    anchor='pos, effect->light.size, effect->light.dist,'
    if text.count(anchor)!=2:raise ValueError('Pinned near fixture registrations differ')
    text=text.replace(anchor,'pos, effect->light.size, Re3FixtureCoronaRange(this,effect->light.dist,pos),')
    # Reuse the pinned native switch verbatim: night, wet weather, flashing,
    # damage and upright checks must agree with the actual bulbs. Surface
    # collection runs once immediately before rendering, not only for models
    # that happened to receive a near PreRender call.
    start=text.index('void\nCEntity::ProcessLightsForEntity(void)')
    end=text.index('\t\t// Corona',start)
    collector=text[start:end].replace('ProcessLightsForEntity','ProcessPixelLights')
    if not native_d3d9:
        # The asset light type and effect ordinal have the same meaning in both
        # renderers. Use the pinned native switch for the owned DX11 callback.
        begin = collector.index('switch(effect->light.lightType)')
        pattern = collector[begin:].strip()
        for original, captured in (
            ('effect->light.lightType', 'pattern'),
            ('CTimer::GetTimeInMilliseconds()', 'fixture.time'),
            ('CClock::GetHours()', 'fixture.hour'),
            ('CWeather::WetRoads', 'fixture.wetRoads'),
            ('CBridge::ShouldLightsBeFlashing()', 'fixture.bridgeFlashing'),
            ('m_randomSeed', 'fixture.seed'),
        ):
            pattern = pattern.replace(original, captured)
        files['src/extras/Gta2kFixturePattern.inc'] = (pattern + '\n').encode('latin1')
    collector+='''        if(lightOn && effect->light.range>0 && !(effect->light.flags & LIGHTFLAG_FOG_ALWAYS)){
            const float gain=Re3EffectsAlphaSpriteBrightness(CTimeCycle::GetSpriteBrightness())/255.f;
            Re3PixelFixtureLight(this,i,pos,effect->light.range,effect->col.r*gain,effect->col.g*gain,effect->col.b*gain);
        }
    }
}
'''
    text=one(text,'CEntity::ProcessLightsForEntity(void)\n{','CEntity::ProcessLightsForEntity(void)\n{\n    Re3PixelFixtureScope pixelFixtureScope;')
    files[name]=('#include "PixelHost.h"\n'+text+'\n'+collector).encode('latin1')
    name='src/entities/Entity.h'
    text=files[name].decode('latin1')
    files[name]=one(text,'void ProcessLightsForEntity(void);','void ProcessLightsForEntity(void);\n    void ProcessPixelLights(void);').encode('latin1')
    for name in ('src/buildings/Building.cpp','src/entities/Dummy.cpp'):
        text=files[name].decode('latin1')
        owner='CBuilding' if 'Building.cpp' in name else 'CDummy'
        text=one(text,'void '+owner+'::ProcessDistantLights()\n{','void '+owner+'::ProcessDistantLights()\n{\n    Re3EffectsLightScope alphaScope(Re3EffectsFixtureLightKind(this));\n    if(bRenderDamaged || !bIsVisible || GetUp().z<.96f)return;')
        start=text.index('\t\tunsigned int\tbAlpha;')
        end=text.index('\t\t// Corona',start)
        text=text[:start]+'''        if(effect->light.size<=0)continue;
        const float CoronaFarClip=Re3FixtureCoronaRange(this,effect->light.dist,pos);
        if(Distance(pos,TheCamera.GetPosition())>=CoronaFarClip ||
           !TheCamera.IsSphereVisible(pos,effect->light.size))continue;
'''+text[end:]
        text=text.replace('(uintptr)this + i + numEffects','(uintptr)this + i')
        text=text.replace('effect->col.b, bAlpha,','effect->col.b, 255,')
        text=text.replace('pos, fRadius, CoronaFarClip,','pos, effect->light.size, CoronaFarClip,')
        files[name]=('#include "EffectsHost.h"\n'+text).encode('latin1')
    name='src/fakerw/fake.cpp';text=files[name].decode('latin1')
    text=one(text,'(*tex)->raster = rw::Raster::convertTexToCurrentPlatform((*tex)->raster);',
        'if(*tex){(*tex)->raster = rw::Raster::convertTexToCurrentPlatform((*tex)->raster);Re3CompleteTextureMips(*tex);}')
    text=one(text,'return Texture::read(name, maskName);','auto* texture=Texture::read(name, maskName);Re3CompleteTextureMips(texture);return texture;')
    files[name]=('#include "TextureMipmapHost.h"\n'+text).encode('latin1')
    name='src/skel/win/win.cpp'
    text=files[name].decode('latin1')
    text=one(text,'\tRe3ModHostStart();','\tRe3ModHostStart();\n\tRe3PixelHostInit();')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    name='src/core/main.cpp';text=files[name].decode('latin1')
    if text.count('CCoronas::Render();')!=2:raise ValueError('Pinned corona draw sites differ')
    text=text.replace('CCoronas::Render();','Re3PixelBeginCoronas();CCoronas::Render();Re3PixelEndCoronas();')
    text=one(text,'\nRenderScene(void)\n{','\nRenderScene(void)\n{\n    Re3PixelBeginWorld();')
    vehicles='\tCRenderer::RenderVehiclesButNotBoats();'
    text=one(text,'#ifndef SQUEEZE_PERFORMANCE\n'+vehicles+'\n#endif','#ifndef SQUEEZE_PERFORMANCE\n\tif(!Re3PixelUsesSurface())'+vehicles.strip()+'\n#endif')
    text=one(text,'\tCWaterLevel::RenderWater();','#ifndef SQUEEZE_PERFORMANCE\n\tif(Re3PixelUsesSurface())'+vehicles.strip()+'\n#endif\n\tRe3PixelSurface();\n\tCWaterLevel::RenderWater();')
    # The selected NewRenderer has its own opaque/transparent split. Resolving
    # only RenderScene's legacy branch silently leaves the live path unchanged.
    text=one(text,'\t// CRenderer::RenderFadingInEntities();\n}',
        '\t// CRenderer::RenderFadingInEntities();\nif(gbRenderVehicles && Re3PixelUsesSurface())\n\tCRenderer::RenderVehicles();\n\tRe3PixelSurface();\n}')
    new_vehicles='if(gbRenderVehicles)\n\t\tCRenderer::RenderVehicles();'
    if text.count(new_vehicles)!=2:raise ValueError('Pinned NewRenderer vehicle passes differ')
    text=text.replace(new_vehicles,'if(gbRenderVehicles && !Re3PixelUsesSurface())\n\t\tCRenderer::RenderVehicles();')
    if text.count('TheCamera.RenderMotionBlur();')!=2:raise ValueError('Pinned world/blur paths differ')
    text=text.replace('TheCamera.RenderMotionBlur();','Re3PixelRender();\n\t\tTheCamera.RenderMotionBlur();')
    text=one(text,'\t\ttbStartTimer(0, "RenderMotionBlur");\n\t\tRe3PixelRender();\n\t\tTheCamera.RenderMotionBlur();','\t\ttbStartTimer(0, "RenderMotionBlur");\n\t\tRe3PixelRender();\n\t\tif(Re3SmaaCutsceneBlurEnabled())TheCamera.RenderMotionBlur();')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    name='src/renderer/Clouds.cpp';text=files[name].decode('latin1')
    text=one(text,'\t// Moon\n','\tRe3PixelRenderSkyBodies();\n\tif(!Re3PixelSkyBodies()){\n\t// Moon\n')
    text=one(text,'\t// Low clouds\n','\t}\n\t// Low clouds\n')
    text=one(text,'\t// Low clouds\n','\tRe3PixelBackground();\n\tif(!Re3PixelHideClouds()){\n\t// Low clouds\n')
    text=one(text,'\t// Rainbow\n','\t}\n\t// Rainbow\n')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    name='src/renderer/Timecycle.cpp';text=files[name].decode('latin1')
    text=one(text,'\tsunPos.Normalise();','''#ifdef EX_PHOTO_MODE
    if(!(CPhotoMode::IsPhotoModeEnabled() && CPhotoMode::HasSunAngleBeenChanged()))
#endif
        Re3PixelSolarDirection(sunPos);
\tsunPos.Normalise();''')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    from tools.source_pixel_aircraft import patch as aircraft
    aircraft(files)
    # Use the same authored lamps for every visible car. The retail point
    # pair belongs only to the local driver and starts behind the bumper.
    name='src/vehicles/Automobile.cpp';text=files[name].decode('latin1')
    driver='if(this == FindPlayerVehicle() && !alarmOff){'
    text=one(text,driver,'''if(Re3PixelUsesSurface()){
            const float distance=(GetPosition()-TheCamera.GetPosition()).Magnitude();
            if(!alarmOff && distance<48.f){
                const float fade=Min(1.f,(48.f-distance)/12.f);
                // Combine intact pairs into one cone and one small rear pool.
                // Keep a surviving single lamp on the correct side.
                auto lamps=[&](CVector point,bool left,bool right,bool front){
                    if(!left && !right)return;
                    point.x*=float(int(right)-int(left));
                    const float gain=fade*(left && right?1.f:.55f);
                    if(front){
                        const auto beam=GetForward()-GetUp()*.055f;
                        Re3PixelLight(CPointLights::LIGHT_DIRECTIONAL,GetMatrix()*point,beam,
                            17.f,.72f*gain,.70f*gain,.64f*gain);
                    }else{
                        const bool brake=m_fBrakePedal>0.f;
                        Re3PixelLight(CPointLights::LIGHT_POINT,GetMatrix()*point-GetForward()*.35f,
                            CVector(0,0,0),brake?4.1f:2.8f,(brake?.64f:.27f)*gain,.012f*gain,.006f*gain);
                    }
                };
                lamps(headLightPos,Damage.GetLightStatus(VEHLIGHT_FRONT_LEFT)==LIGHT_STATUS_OK,
                                   Damage.GetLightStatus(VEHLIGHT_FRONT_RIGHT)==LIGHT_STATUS_OK,true);
                lamps(tailLightPos,Damage.GetLightStatus(VEHLIGHT_REAR_LEFT)==LIGHT_STATUS_OK,
                                   Damage.GetLightStatus(VEHLIGHT_REAR_RIGHT)==LIGHT_STATUS_OK,false);
            }
        }else '''+driver)
    if '#include "PixelHost.h"' not in text:text='#include "PixelHost.h"\n'+text
    files[name]=text.encode('latin1')
    name='src/renderer/PointLights.cpp';text=files[name].decode('latin1')
    text=one(text,'CPointLights::InitPerFrame(void)\n{','CPointLights::InitPerFrame(void)\n{\n    Re3PixelResetLights();')
    text=one(text,'\tCVector dist;\n\tfloat distance;','    Re3PixelLight(type,coors,dir,radius,red,green,blue);\n\tCVector dist;\n\tfloat distance;')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    name='src/entities/Entity.cpp';text=files[name].decode('latin1')
    text=one(text,'CEntity::Render(void)\n{','CEntity::Render(void)\n{\n    if(Re3PixelReplaceBeam(this))return;\n    Re3PixelSelectWorldEmission(this);')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    name='src/rw/VisibilityPlugins.cpp';text=files[name].decode('latin1')
    text=one(text,'CEntity *e = node->item.entity;','CEntity *e = node->item.entity;\n        if(Re3PixelReplaceBeam(e))continue;')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    name='src/renderer/WaterLevel.cpp';text=files[name].decode('latin1')
    text=one(text,'\tTempBufferVerticesStored = 0;\n\tTempBufferIndicesStored = 0;\n\t\n\tRwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)gpWaterRaster);','\tRe3PixelWaterColour(color.red,color.green,color.blue);\n\tTempBufferVerticesStored = 0;\n\tTempBufferIndicesStored = 0;\n\t\n\tRwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)gpWaterRaster);')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    name='src/renderer/Renderer.cpp';text=files[name].decode('latin1')
    # The classic sorted list normally contains boats alone. PixelGFX
    # already consumes its non-boat half before the surface resolve. Populate
    # it once so wet paint and the vehicle depth enter the same frame.
    a='if(e->IsVehicle() && ((CVehicle*)e)->IsBoat()){\n\t\t\t\tei.ent = e;'
    text=one(text,a,a.replace('((CVehicle*)e)->IsBoat()', '(((CVehicle*)e)->IsBoat() || Re3PixelUsesSurface())'))
    text=one(text,'gSortedVehiclesAndPeds.Init(40);','gSortedVehiclesAndPeds.Init(160);')
    text=one(text,'gSortedVehiclesAndPeds.InsertSorted(ei);\n\t\t\t}else{',
             'if(!gSortedVehiclesAndPeds.InsertSorted(ei))RenderOneNonRoad(e);\n\t\t\t}else{')
    text=one(text,'CRenderer::RenderOneBuilding(CEntity *ent, float camdist)\n{','CRenderer::RenderOneBuilding(CEntity *ent, float camdist)\n{\n    if(Re3PixelReplaceBeam(ent))return;\n    Re3PixelSelectWorldEmission(ent);')
    files[name]=('#include "PixelHost.h"\n'+text).encode('latin1')
    if not native_d3d9:return
    patch_weather(files)
    files["src/extras/PixelStorm.h"] = (Path(__file__).resolve().parents[1] / "src/mod_api/PixelStorm.h").read_bytes()
    name='vendor/librw/src/d3d/d3ddevice.cpp';text=files[name].decode('latin1')
    text=one(text,'D3d9Globals d3d9Globals;','D3d9Globals d3d9Globals;\nvoid* (*re3PixelDepthProvider)(Camera*,void*)=nil;\nvoid (*re3PixelReleaseProvider)()=nil;')
    text=one(text,'\t\tsetDepthSurface(natras->texture);','\t\tsetDepthSurface(re3PixelDepthProvider?re3PixelDepthProvider(cam,natras->texture):natras->texture);')
    text=one(text,'\treleaseVidmemRasters();','\tif(re3PixelReleaseProvider)re3PixelReleaseProvider();\n\treleaseVidmemRasters();')
    # The native replay uses librw setters, while its caller restores D3D via a
    # state block. Preserve BOTH cache layers, including material/light constants.
    # Otherwise a later draw may skip an upload because only the cache changed.
    capture=r'''
void re3PixelMaterialReplay(void (*draw)(void*), void* context)
{
    flushCache();
#define PIXEL_SAVE(name) decltype(name) saved_##name; memcpy(&saved_##name,&name,sizeof(name));
    PIXEL_SAVE(rwStateCache) PIXEL_SAVE(deviceCache) PIXEL_SAVE(d3dShaderState)
    PIXEL_SAVE(d3dmaterial) PIXEL_SAVE(stateCache) PIXEL_SAVE(d3dStates)
    PIXEL_SAVE(numDirtyStates) PIXEL_SAVE(dirtyStates)
    PIXEL_SAVE(numDirtyTextureStageStates) PIXEL_SAVE(dirtyTextureStageStates)
    PIXEL_SAVE(textureStageStateCache) PIXEL_SAVE(d3dTextureStageStates)
    PIXEL_SAVE(d3dSamplerStates)
#undef PIXEL_SAVE
    draw(context);
#define PIXEL_RESTORE(name) memcpy(&name,&saved_##name,sizeof(name));
    PIXEL_RESTORE(rwStateCache) PIXEL_RESTORE(deviceCache) PIXEL_RESTORE(d3dShaderState)
    PIXEL_RESTORE(d3dmaterial) PIXEL_RESTORE(stateCache) PIXEL_RESTORE(d3dStates)
    PIXEL_RESTORE(numDirtyStates) PIXEL_RESTORE(dirtyStates)
    PIXEL_RESTORE(numDirtyTextureStageStates) PIXEL_RESTORE(dirtyTextureStageStates)
    PIXEL_RESTORE(textureStageStateCache) PIXEL_RESTORE(d3dTextureStageStates)
    PIXEL_RESTORE(d3dSamplerStates)
#undef PIXEL_RESTORE
}
'''
    text=one(text,'static D3DMATERIAL9 d3dmaterial;','static D3DMATERIAL9 d3dmaterial;\n'+capture)
    files[name]=text.encode('latin1')

    # The active Leeds-style world renderer bypasses lightingCB_Shader.
    # Set the same per-atomic gain in both opaque and deferred mesh passes.
    name='src/extras/custompipes_d3d9.cpp';text=files[name].decode('latin1')
    text='#include "PixelHost.h"\nnamespace rw { namespace d3d { extern float gta2kWorldPrelight; extern bool gta2kWorldEmission; } }\n'+text
    # Remove only the authored fake billboard-light cards when material
    # lighting is active. Preserve real bulbs, supports and disabled fallback.
    prefix,text=text.split('namespace WorldRender',1)
    anchor='Material *m = inst->material;'
    if text.count(anchor)!=2:raise ValueError('Pinned world material loops differ')
    text=text.replace(anchor,anchor+'\n            if(Re3PixelSkipLightCard(m->texture?m->texture->name:nullptr,building->model))continue;')
    anchor='\t\t\tdrawInst(building->instHeader, inst);'
    text=one(text,anchor,'\t\t\tsetVertexShader(default_amb_VS);\n\t\t\tRe3PixelForwardSign(m->texture?m->texture->name:nullptr,m->color.red,m->color.green,m->color.blue,building->model);\n'+anchor)
    files['src/extras/PixelSignShader.h']=(Path(__file__).resolve().parents[1]/'src/source/PixelSignShader.h').read_bytes()
    files['src/extras/PixelSignMaterials.h']=(Path(__file__).resolve().parents[1]/'src/source/PixelSignMaterials.h').read_bytes()
    files['src/extras/PixelSignVertexShader.h']=(Path(__file__).resolve().parents[1]/'src/source/PixelSignVertexShader.h').read_bytes()
    files['src/extras/FacadeWindowLayouts.h']=(Path(__file__).resolve().parents[1]/'src/source/FacadeWindowLayouts.h').read_bytes()
    text=one(text,'\tbool lighting;','\tbool lighting;\n    bool emission;\n    int model;')
    anchor='building->lighting = !!(atomic->geometry->flags & rw::Geometry::LIGHT);'
    if text.count(anchor)!=2:raise ValueError('Pinned world material paths differ')
    text=text.replace(anchor,anchor+'\n    building->emission=gta2kWorldEmission;\n    building->model=Re3PixelWorldModel();')
    anchor='d3ddevice->SetVertexShaderConstantF(VSLOC_combined, (float*)&building->combinedMat, 4);'
    if text.count(anchor)!=2:raise ValueError('Pinned world draw paths differ')
    text=text.replace(anchor,anchor+'\n            const float gain[]={building->lighting && !building->emission?gta2kWorldPrelight:1.f,0,0,0};\n            d3ddevice->SetVertexShaderConstantF(95,gain,1);')
    files[name]=(prefix+'namespace WorldRender'+text).encode('latin1')

    # Pinned world VS adds prelight before ambient; attenuate it separately.
    root=Path(__file__).resolve().parents[1]
    for header in (root/'src/source/night-shaders').glob('*.h'):
        files['vendor/librw/src/d3d/shaders/'+header.name]=header.read_bytes()
    name='vendor/librw/src/d3d/d3drender.cpp';text=files[name].decode('latin1')
    text=one(text,'IDirect3DDevice9 *d3ddevice = nil;','IDirect3DDevice9 *d3ddevice = nil;\nfloat gta2kWorldPrelight=1;\nbool gta2kWorldEmission=false;')
    text=one(text,'lightingCB_Shader(Atomic *atomic)\n{','lightingCB_Shader(Atomic *atomic)\n{\n    const float gain[]={atomic->geometry->flags & rw::Geometry::LIGHT?gta2kWorldPrelight:1.f,0,0,0};\n    d3ddevice->SetVertexShaderConstantF(95,gain,1);')
    files[name]=text.encode('latin1')

    name='vendor/librw/src/d3d/d3dimmed.cpp';text=files[name].decode('latin1')
    text=one(text,'im3DTransform(void *vertices, int32 numVertices, Matrix *world, uint32 flags)\n{','im3DTransform(void *vertices, int32 numVertices, Matrix *world, uint32 flags)\n{\n    const float gain[]={1,0,0,0};d3ddevice->SetVertexShaderConstantF(95,gain,1);')
    files[name]=text.encode('latin1')
