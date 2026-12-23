"""Copy tab facts/input; keep page actions and texture leases native."""
from pathlib import Path
from tools.source_distances import one
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    for name in ('MenuNavigationHost.cpp','MenuNavigationHost.h','MenuNavigationService.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/core/Frontend.cpp';s='#include "MenuNavigationHost.h"\n'+files[path].decode('utf8')
    marker='    if(Re3CampaignMenuInput(*this))return;'
    s=one(s,'    if(Re3GalleryInput(*this))return;','')
    s=one(s,marker,'    if(Re3MenuNavigationInput(*this))return;\n    if(Re3GalleryInput(*this))return;\n'+marker);files[path]=s.encode('utf8')
    path='src/extras/MenuHost.cpp';s='#include "MenuNavigationHost.h"\n'+files[path].decode('utf8')
    s=one(s,'DrawPointer(menu);return true;','Re3MenuNavigationDraw(menu,frame);DrawPointer(menu);return true;');files[path]=s.encode('utf8')
    path='src/extras/MenuPresentationHost.cpp';s='#include "MenuNavigationHost.h"\n'+files[path].decode('utf8')
    s=one(s,'service->draw_frame(service->user,&frame);','service->draw_frame(service->user,&frame);Re3MenuNavigationDraw(menu,frame);');files[path]=s.encode('utf8')
