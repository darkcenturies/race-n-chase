"""Native registration, input and renderer capabilities for the .val trainer."""
from pathlib import PurePosixPath
import re

def once(source,old,new):
    if source.count(old)!=1:raise ValueError('Trainer integration point differs: '+old[:80])
    return source.replace(old,new)

def patch(files):
    for path,data in tuple(files.items()):
        if not path.startswith('src/'):continue
        name=PurePosixPath(path).name;s=data.decode('latin1')
        if name=='debugmenu.cpp':s='// Native DebugMenu registrations are owned by TrainerHost.cpp.\n'
        elif name=='main.cpp':
            block='#ifdef DEBUGMENU\n\tDebugMenuRender();\n#endif\n'
            s=once(s,block,'')
            pattern=r'(\tCHud::DrawAfterFade\(\);\n(?:[^\n]*\n){0,4}?\tCFont::DrawFonts\(\);)'
            s,count=re.subn(pattern,lambda match:match[0]+'\n'+block,s)
            if count!=1:raise ValueError('Trainer after-fade renderer point differs')
        elif name=='Wanted.cpp':
            s='#include "TrainerHost.h"\n'+s
            s=once(s,'\tif (m_nChaos > nMaximumWantedLevel)\n\t\tm_nChaos = nMaximumWantedLevel;','\tconst int32 chaosCap=Re3TrainerWantedCap(this,nMaximumWantedLevel);\n\tif(m_nChaos>chaosCap)m_nChaos=chaosCap;')
        elif name=='win.cpp':
            s='#include "TrainerHost.h"\n'+s
            s=once(s,'psMouseSetPos(RwV2d *pos)\n{','psMouseSetPos(RwV2d *pos)\n{\n\tif(Re3TrainerIsOpen() || GetForegroundWindow()!=PSGLOBAL(window))return;')
            s=s.replace('ClipCursor(','Re3TrainerClipCursor(')
            marker='#include "modloader.h"'
            s=once(s,marker,marker+'\nstatic BOOL Re3TrainerClipCursor(const RECT* rect){return ::ClipCursor(Re3TrainerIsOpen()?nullptr:rect);}\n')
        elif name=='Game.cpp':
            s='#include "TrainerHost.h"\n'+s
            marker='CGame::ShutdownRenderWare(void)\n{'
            s=once(s,marker,marker+'\n\tRe3TrainerShutdown();')
        else:continue
        files[path]=s.encode('latin1')
