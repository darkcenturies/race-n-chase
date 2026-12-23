"""Native splash dictionary ownership with module-owned campaign selection."""
from pathlib import Path
from tools.source_alpha_edition import patch_alpha_edition
ROOT=Path(__file__).resolve().parents[1]


def patch(files):
    for name in ('LoadingService.h','LoadingHost.h','LoadingHost.cpp'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for path,data in tuple(files.items()):
        name=Path(path).name
        if not path.startswith('src/') or name not in ('main.cpp','win.cpp','glfw.cpp','Script6.cpp'):continue
        source=patch_alpha_edition(name,data.decode('latin1'))
        source=source.replace('AlphaEditionAssets.h','LoadingHost.h').replace('Gta2kEditionSplash','Re3LoadingSplash').replace('Gta2kEditionRandomSplash','Re3LoadingNextScreen')
        if name=='win.cpp':
            source='#include "LoadingHost.h"\n'+source
            if source.count('gbNoMovies')!=3:raise ValueError('Pinned Windows intro flow differs')
            source=source.replace('gbNoMovies','Re3LoadingSkipMovies(gbNoMovies)')
        files[path]=source.encode('latin1')
