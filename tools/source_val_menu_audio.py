"""Native stream lifecycle remains in the host; track/ownership policy in .val."""
from tools.source_menu_music import patch_menu_music


def patch(files):
    for path in ('src/audio/MusicManager.cpp','src/core/Frontend.cpp','src/core/main.cpp','src/audio/sampman_oal.cpp'):
        data=patch_menu_music(path.rsplit('/',1)[-1],files[path].decode('latin1'))
        data=data.replace('#include "Gta2kSettings.h"\n','')
        files[path]=data.encode('latin1')
