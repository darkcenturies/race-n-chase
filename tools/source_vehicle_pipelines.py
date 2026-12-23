"""Native D3D9 Spec and Env adaptations; preserve the existing two mode IDs."""
from tools.source_distances import one

def patch_vehicle_pipelines(name,s):
    if name=='Game.cpp':
        # DEFAULT.DAT can load vehicle clumps immediately. On a restart their
        # MatFX must bind this game's textures, before any model is loaded.
        s=one(s,'\tCVehicleModelInfo::LoadEnvironmentMaps();\n','')
        marker='\tCTxdStore::SetCurrentTxd(gameTxdSlot);'
        s=one(s,marker,marker+'\n\tCVehicleModelInfo::LoadEnvironmentMaps();')
    elif name=='VehicleModelInfo.cpp':
        s='#include "VehicleMaterials.h"\n'+s
        s=one(s,'\tPreprocessHierarchy();\n\tFindEditableMaterialList();','\tPreprocessHierarchy();\n\tGta2kVehicleMaterials(this);\n\tFindEditableMaterialList();')
        s=one(s,'\t\tRpClumpForAllAtomics(m_clump, SetEnvironmentMapCB, m_envMap);','\t\tRpClumpForAllAtomics(m_clump, SetEnvironmentMapCB, m_envMap);\n\t\tfor(i = 0; i < m_numComps; i++) SetEnvironmentMapCB(m_comps[i], m_envMap);')
        s=one(s,'\tCustomPipes::AttachVehiclePipe(m_clump);','\tCustomPipes::AttachVehiclePipe(m_clump);\n\tfor(i = 0; i < m_numComps; i++) CustomPipes::AttachVehiclePipe(m_comps[i]);')
        old='\t\tif(ms_pEnvironmentMaps[i])\n\t\t\tRwTextureDestroy(ms_pEnvironmentMaps[i]);'
        s=one(s,old,'\t\tif(ms_pEnvironmentMaps[i]){\n\t\t\tRwTextureDestroy(ms_pEnvironmentMaps[i]);\n\t\t\tms_pEnvironmentMaps[i] = nil;\n\t\t}')
    elif name=='VisibilityPlugins.h':
        s=one(s,'\tunion AtomicExt\n\t{\n\t\tCSimpleModelInfo *modelInfo;\t// used by SimpleModelInfo\n\t\tint flags;\t\t\t// used by ClumpModelInfo\n\t};',
            '\tstruct AtomicExt\n\t{\n\t\tunion { CSimpleModelInfo *modelInfo; int flags; };\n\t\tbool gta2kVehicleWreck;\n\t};')
        s=one(s,'\tstatic int GetAtomicId(RpAtomic *atomic);','\tstatic int GetAtomicId(RpAtomic *atomic);\n\tstatic void SetAtomicVehicleWreck(RpAtomic*, bool);\n\tstatic bool GetAtomicVehicleWreck(RpAtomic*);')
    elif name=='VisibilityPlugins.cpp':
        s='#include "VehicleMaterials.h"\n'+s
        s=one(s,'CVisibilityPlugins::PluginAttach(void)\n{','CVisibilityPlugins::PluginAttach(void)\n{\n#ifdef GTA2K_SOURCE_TESTING\n\tGta2kVehicleMaterialTestingAttach();\n#endif')
        s=one(s,'\tATOMICEXT(object)->modelInfo = nil;','\tATOMICEXT(object)->modelInfo = nil;\n\tATOMICEXT(object)->gta2kVehicleWreck = false;')
        s+='''
void CVisibilityPlugins::SetAtomicVehicleWreck(RpAtomic* atomic,bool wreck){ATOMICEXT(atomic)->gta2kVehicleWreck=wreck;}
bool CVisibilityPlugins::GetAtomicVehicleWreck(RpAtomic* atomic){return ATOMICEXT(atomic)->gta2kVehicleWreck;}
'''
    elif name in ('Entity.cpp','Automobile.cpp','Boat.cpp'):
        s='#include "VehiclePipelines.h"\n'+s
        cls={'Entity.cpp':'CEntity','Automobile.cpp':'CAutomobile','Boat.cpp':'CBoat'}[name]
        marker=cls+('::Render()\n{' if name=='Boat.cpp' else '::Render(void)\n{')
        s=one(s,marker,marker+'\n\tGta2kVehicleWreckState(this);')
        if name!='Entity.cpp':
            s=one(s,'\tbRenderScorched = true;','\tbRenderScorched = true;\n\tGta2kVehicleWreckState(this);')
    elif name=='custompipes.h':
        s=one(s,'VEHICLEPIPE_NEO\n','VEHICLEPIPE_NEO,\n\tVEHICLEPIPE_SPEC,\n\tVEHICLEPIPE_ENV\n')
    elif name=='custompipes.cpp':
        s=one(s,'int32 VehiclePipeSwitch = VEHICLEPIPE_MATFX;','int32 VehiclePipeSwitch = VEHICLEPIPE_ENV;')
        s=one(s,'#include "common.h"','#include "common.h"\n#include "VehiclePipelines.h"')
        s=one(s,'if(VehiclePipeSwitch != VEHICLEPIPE_NEO)','if(VehiclePipeSwitch != VEHICLEPIPE_NEO && VehiclePipeSwitch != VEHICLEPIPE_ENV)')
        s=one(s,'\t// Neo does this differently', '#ifdef RW_D3D9\n\tif(VehiclePipeSwitch==VEHICLEPIPE_ENV && Gta2kSphereEnvMapRender())return;\n#endif\n\t// Neo does this differently')
        s=one(s,'\tRwCameraEndUpdate(Scene.camera);','\tif(!EnvMapCam || !EnvMapTex)return;\n#ifdef GTA2K_SOURCE_TESTING\n    ++Gta2kVehicleEnvCaptures;\n#endif\n\tRwCameraEndUpdate(Scene.camera);')
    elif name=='custompipes_d3d9.cpp':
        s=one(s,'#include "common.h"','#include "common.h"\n#include "VehiclePipelines.h"\n#include "VehicleShaders.h"\n#include "Pools.h"\n#include "PointLights.h"')
        s=one(s,'static void *neoVehicle_PS;','static void *neoVehicle_PS;\n#include "VehiclePipelinesD3D9.h"')
        marker='\t// TODO: make this less of a kludge'
        s=one(s,marker,'\tGta2kVehicleReflectionScope gta2kWreckScope(atomic);\n\tif(Gta2kVehicleRenderD3D9(atomic,header))return;\n#ifdef GTA2K_SOURCE_TESTING\n    if(Gta2kVehicleCountDraw(atomic) && !bRenderingEnvMap && VehiclePipeSwitch>=0 && VehiclePipeSwitch<2)++Gta2kVehiclePipeDraws[VehiclePipeSwitch];\n#endif\n'+marker)
        s=one(s,'\tassert(neoVehicle_PS);','\tassert(neoVehicle_PS);\n\tGta2kCreateVehicleShaders();')
        s=one(s,'DestroyVehiclePipe(void)\n{','DestroyVehiclePipe(void)\n{\n\tGta2kDestroyVehicleShaders();')
    elif name=='custompipes_gl.cpp':
        s='#include "VehiclePipelines.h"\n'+s
        marker='\t// TODO: make this less of a kludge'
        s=one(s,marker,'\tGta2kVehicleReflectionScope gta2kWreckScope(atomic);\n'+marker)
    elif name=='re3.cpp':
        s=one(s,'#include "common.h"','#include "common.h"\n#include "VehiclePipelines.h"')
        marker='    ReadIniIfExists("Graphics","VehiclePipeline", &CustomPipes::VehiclePipeSwitch);'
        s=one(s,marker,marker+'\n    Gta2kVehiclePipelineLoaded();')
        s=one(s,'const char *vehpipenames[] = { "MatFX", "Neo" };','const char *vehpipenames[] = { "MatFX", "Neo", "Spec", "Env" };')
        s=one(s,'CustomPipes::VEHICLEPIPE_NEO, vehpipenames','\n#ifdef RW_D3D9\n            CustomPipes::VEHICLEPIPE_ENV,\n#else\n            CustomPipes::VEHICLEPIPE_NEO,\n#endif\n            vehpipenames')
    elif name=='MenuScreensCustom.cpp':
        s=one(s,'#include "common.h"','#include "common.h"\n#include "VehiclePipelines.h"')
        marker='static const char* gta2kShadowChoices[]='
        definitions='''#ifdef RW_D3D9
static const char* gta2kVehicleChoices[]={"FM_PMAT","FM_PNEO","FM_PSPC","FM_PENV"};
#else
static const char* gta2kVehicleChoices[]={"FM_PMAT","FM_PNEO"};
#endif
'''
        s=one(s,marker,definitions+marker)
        marker='        MENUACTION_CFO_SELECT,"FM_HOR"'
        s=one(s,marker,'        MENUACTION_CFO_SELECT,"FM_VPIP",{new CCFOSelect(&Gta2kVehiclePipeline,nil,nil,gta2kVehicleChoices,ARRAY_SIZE(gta2kVehicleChoices),false,Gta2kVehiclePipelineChanged)},\n'+marker)
        s=one(s,'    Gta2kShadowMode=2;','    Gta2kShadowMode=2;\n    Gta2kVehiclePipelineChanged(Gta2kVehiclePipeline,3);')
    if name in ('custompipes_d3d9.cpp','custompipes_gl.cpp'):
        # The world callback also renders static wreck props. Honour the
        # geometry's MODULATE flag, including untextured painted surfaces.
        start=s.index('worldRenderCB(');end=s.index('\nvoid\nCreateWorldPipe',start)
        world=s[start:end]
        world=one(world,'\t\tRGBA color = { 255, 255, 255, m->color.alpha };\n\t\tsetMaterial(color, m->surfaceProps);',
            '\t\tsetMaterial(atomic->geometry->flags, m->color, m->surfaceProps);')
        s=s[:start]+world+s[end:]
    return s
