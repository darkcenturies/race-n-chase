"""Route native range/LOD/shadow primitives to required campaign policy."""
from pathlib import PurePosixPath
from tools.source_distances import patch_distances,one


def patch(files):
    selected={'CarCtrl.cpp','Population.cpp','config.h','CarCtrl.h','Population.h','PathFind.h','PathFind.cpp',
              'VisibilityPlugins.cpp','SimpleModelInfo.cpp','Ped.cpp','Shadows.cpp','Renderer.cpp'}
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        if name in selected:
            files[path]=patch_distances(name,data.decode('latin1')).encode('latin1')
def lifecycle(files):
    for path,data in tuple(files.items()):
        if PurePosixPath(path).name=='Game.cpp':
            source='#include "SpatialHost.h"\n'+data.decode('latin1')
            source=one(source,'\tRe3ModHostEvent(RE3_MOD_PROCESS);','\tRe3ModHostEvent(RE3_MOD_PROCESS);\n\tRe3SpatialSync();')
            source=one(source,'\tstrcpy(aDatFile, datFile);','\tRe3SpatialSync();\n\tstrcpy(aDatFile, datFile);')
            files[path]=source.encode('latin1')
        elif PurePosixPath(path).name=='main.cpp':
            source='#include "SpatialHost.h"\n'+data.decode('latin1')
            source=one(source,'\tRe3ModHostEvent(RE3_MOD_RENDER_WORLD);','\tRe3SpatialSync();\n\tRe3ModHostEvent(RE3_MOD_RENDER_WORLD);')
            files[path]=source.encode('latin1')
