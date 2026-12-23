"""Native evaluated-mesh and shadow texture leases; policy is in the .val."""
from pathlib import Path
from tools.source_dynamic_shadows import patch_dynamic_shadows
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    for name in ('ShadowHost.cpp','ShadowHost.h','ShadowService.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for name in ('Shadows.cpp','Shadows.h'):
        path='src/render/'+name
        if path not in files:path='src/renderer/'+name
        source=patch_dynamic_shadows(name,files[path].decode('latin1'))
        source=source.replace('#include "DynamicShadows.h"\n#include "Gta2kSettings.h"','#include "ShadowHost.h"')
        source=source.replace('#include "ShadowPoolProbe.h"','')
        source=source.replace('#ifdef GTA2K_SOURCE_TESTING\n    shadowPoolProbe::Scope poolProbe(ppPolyBunch);\n    if(poolProbe.skip)continue;\n#else\n','')
        source=source.replace('if(ppPolyBunch != NULL && pEmptyBunchList == NULL)continue;\n#endif','if(ppPolyBunch != NULL && pEmptyBunchList == NULL)continue;')
        source=source.replace('#ifdef GTA2K_SOURCE_TESTING\n    shadowPoolProbe::Dump();\n#endif\n','')
        source=source.replace('Gta2kShadowMode==0','Re3ShadowMode()==0')
        files[path]=source.encode('latin1')
