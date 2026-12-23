"""Bounded native replacement of the reviewed EIGHT passenger leg."""
from tools.source_graphics_tweaks import one

def patch_luigi_girls(name, source):
    if name == 'Script.cpp':
        source = '#include "LuigiGirls.h"\n' + source
        source = one(source, 'int8 CRunningScript::ProcessOneCommand()\n{',
                     'int8 CRunningScript::ProcessOneCommand()\n{\n    if(Gta2kGirlsCommand(this))return 1;')
        source = one(source, 'CTheScripts::Init()\n{', 'CTheScripts::Init()\n{\n    Gta2kGirlsReset();')
    elif name == 'Script4.cpp':
        source = '#include "LuigiGirls.h"\n' + source
        source = one(source, 'void CTheScripts::DrawScriptSpheres()\n{',
                     'void CTheScripts::DrawScriptSpheres()\n{\n    Gta2kGirlsDraw();')
    elif name == 'Game.cpp':
        source = '#include "LuigiGirls.h"\n' + source
        source = source.replace('CTheScripts::Process();', 'CTheScripts::Process();\n        Gta2kGirlsUpdate();')
        for signature in ('bool CGame::ShutDown(void)', 'void CGame::ShutDownForRestart(void)'):
            source = one(source, signature+'\n{', signature+'\n{\n    Gta2kGirlsReset();')
    return source
