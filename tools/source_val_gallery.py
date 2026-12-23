"""Photo gallery: native input/canvas snapshots, module-owned CPU decoding."""
from pathlib import Path
from tools.source_graphics_tweaks import one
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    for name in ('GalleryService.h','GalleryHost.h','GalleryHost.cpp'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/Frontend.cpp';s=files[path].decode()
    s=one(s,'#include "common.h"','#include "common.h"\n#include "GalleryHost.h"')
    s=one(s,'CMenuManager::Draw()\n{','CMenuManager::Draw()\n{\n    if(Re3GalleryDraw(*this))return;')
    s=one(s,'CMenuManager::ProcessButtonPresses(void)\n{','CMenuManager::ProcessButtonPresses(void)\n{\n    if(Re3GalleryInput(*this))return;')
    s=one(s,'\tm_bSpritesLoaded = true;','\tRe3GalleryPrepare();\n\tm_bSpritesLoaded = true;')
    files[path]=s.encode()
