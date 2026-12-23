"""Loaded-SCM capture and mission-flow integration over the pinned native VM."""
import re
from tools.scm_gta3 import schema_text
from tools.source_graphics_tweaks import one

def schema_header(header,debug):
    commands=schema_text(header,debug)
    queries={name for name,flag in re.findall(r'REGISTER_COMMAND\(COMMAND_(\w+), INPUT_ARGUMENTS\(.*?\), OUTPUT_ARGUMENTS\(.*?\), (true|false),',debug) if flag=='true'}
    # ScriptDebug marks CREATE_OBJECT as conditional, but its actual native
    # handler never updates the compare flag. Keep that side effect executable.
    queries.discard('CREATE_OBJECT')
    rows=[]
    for i in range(max(commands)+1):
        if i not in commands:rows.append('{nullptr,"",false}');continue
        name,args=commands[i]
        types=''.join('s' if a=='ARGTYPE_STRING' else 'v' if a=='ARGUMENTS' else 'n' for a in args)
        rows.append('{"'+name+'","'+types+'",'+('true' if name in queries else 'false')+'}')
    return ('// Derived API metadata from the pinned native ScriptCommands/ScriptDebug. No mission data.\n'
        '#pragma once\n#include "MissionFlowGraph.h"\nnamespace gta2k::mission {inline constexpr Spec Schema[]={\n'+',\n'.join(rows)+'\n};}\n').encode()

def patch_mission_flow(name,source):
    if name=='Script.cpp':
        source='#include "MissionFlow.h"\n'+source
        source=one(source,'\tCFileMgr::Read(mainf, (char*)ScriptSpace, SIZE_MAIN_SCRIPT);',
            '\tGta2kMissionFlowRead(mainf);\n\tCFileMgr::Read(mainf, (char*)ScriptSpace, SIZE_MAIN_SCRIPT);')
        source=one(source,'\tpNew->AddScriptToList(&pActiveScripts);','\tpNew->AddScriptToList(&pActiveScripts);\n    Gta2kMissionFlowThread(pNew,ip);')
    elif name=='Script6.cpp':
        source='#include "MissionFlow.h"\n'+source
        site='case COMMAND_LOAD_AND_LAUNCH_MISSION_INTERNAL:\n\t{\n\t\tCollectParameters(&m_nIp, 1);'
        source=one(source,site,site+'\n        if(Gta2kMissionFlowSkipLaunch(ScriptParams[0]))return 0;')
    elif name=='Game.cpp':
        source='#include "MissionFlow.h"\n'+source
        # Includes initialisation and normal gameplay: the state builder owns
        # a native New Game restart and observes the actual main initialiser.
        source=source.replace('CTheScripts::Process();','CTheScripts::Process();\n        Gta2kMissionFlowUpdate();')
        source=source.replace('FrontEndMenuManager.Process();','FrontEndMenuManager.Process();\n        Gta2kMissionFlowAfterFrontend();')
    elif name=='main.cpp':
        source='#include "MissionFlow.h"\n'+source
        site='FrontEndMenuManager.Process();'
        if site not in source:raise ValueError('Native frontend restart boundary changed')
        source=source.replace(site,site+'\n        Gta2kMissionFlowAfterFrontend();')
    return source
