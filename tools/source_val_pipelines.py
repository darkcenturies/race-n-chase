"""Native mesh/camera primitives for campaign-provided vehicle shading."""
from pathlib import Path
import re
from tools.source_vehicle_pipelines import patch_vehicle_pipelines
from tools.source_distances import one
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    for name in ('PipelineHost.cpp','PipelineHost.h','PipelineService.h','PipelineD3D9.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    names={'VisibilityPlugins.h','VisibilityPlugins.cpp','Entity.cpp','Automobile.cpp','Boat.cpp','custompipes.h','custompipes.cpp','custompipes_d3d9.cpp','custompipes_gl.cpp'}
    for path,data in tuple(files.items()):
        name=path.rsplit('/',1)[-1]
        if not path.startswith('src/') or name not in names:continue
        s=patch_vehicle_pipelines(name,data.decode('latin1'))
        s=re.sub(r'#ifdef GTA2K_SOURCE_TESTING\n.*?#endif\n','',s,flags=re.S)
        s=s.replace('#include "VehiclePipelines.h"','#include "PipelineHost.h"')
        s=s.replace('#include "VehicleShaders.h"','#include "EffectsHost.h"')
        s=s.replace('#include "VehiclePipelinesD3D9.h"','#include "PipelineD3D9.h"')
        s=s.replace('Gta2kVehicleWreckState','Re3PipelineWreckState').replace('Gta2kVehicleReflectionScope','Re3PipelineReflectionScope').replace('Gta2kSphereEnvMapRender','Re3PipelineSphereRender')
        if name in ('Entity.cpp','Automobile.cpp'):
            s='#include "SmaaHost.h"\n'+s
            s=one(s,'    Re3EffectsVehicleScope effectVehicleScope(this);','    Re3EffectsVehicleScope effectVehicleScope(this);\n    Re3SmaaVehicleScope inkVehicleScope(this);')
        if name=='custompipes.cpp':
            # Native Extended remains MatFX unless the loaded service selects another mode.
            s=one(s,'int32 VehiclePipeSwitch = VEHICLEPIPE_ENV;','int32 VehiclePipeSwitch = VEHICLEPIPE_MATFX;')
            s=one(s,'EnvMapRender(void)\n{','EnvMapRender(void)\n{\n    Re3PipelineSync();')
        if name=='custompipes_d3d9.cpp':
            s=one(s,'#include "PipelineHost.h"','#include "PipelineHost.h"\n#include "NodeName.h"\n#include "Coronas.h"\n#include "TimeModelInfo.h"')
            s=one(s,'\tRe3PipelineReflectionScope gta2kWreckScope(atomic);','\tRe3PipelineSync();\n\tRe3PipelineReflectionScope gta2kWreckScope(atomic);')
            s=one(s,'namespace CustomPipes {','namespace rw { namespace d3d {extern void* re3InkWorldOriginal;} }\nnamespace CustomPipes {')
            s=one(s,'assert(neoWorldIII_PS);','assert(neoWorldIII_PS);\n    rw::d3d::re3InkWorldOriginal=neoWorldIII_PS;')
            s=one(s,'rw::d3d::destroyPixelShader(neoWorldIII_PS);','rw::d3d::re3InkWorldOriginal=nil;\n    rw::d3d::destroyPixelShader(neoWorldIII_PS);')
        files[path]=s.encode('latin1')
