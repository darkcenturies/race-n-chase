"""VM, mission cleanup and native marker hooks for the campaign passenger leg."""
from pathlib import PurePosixPath
from tools.source_luigi_girls import patch_luigi_girls


def patch(files):
    for path,data in tuple(files.items()):
        name=PurePosixPath(path).name
        if name not in {'Script.cpp','Script4.cpp','Game.cpp'}:
            continue
        source=patch_luigi_girls(name,data.decode('latin1')).replace('LuigiGirls.h','GirlsHost.h')
        for suffix in ('Command','Update','Reset','Draw'):
            source=source.replace('Gta2kGirls'+suffix,'Re3Girls'+suffix)
        files[path]=source.encode('latin1')
