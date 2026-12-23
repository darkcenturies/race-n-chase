"""Player access to retained tutorial missions; optional nearby police icons."""
def once(s,old,new):
    if s.count(old)!=1:raise ValueError('Tutorial/radar integration site differs: '+old[:70])
    return s.replace(old,new)
def patch_ios_tutorials(name,s):
    if name=='Game.cpp':
        s='#include "IosTutorials.h"\n'+s
        before,body=s.split('void CGame::Process(void)',1)
        s=before+'void CGame::Process(void)'+once(body,'CTheScripts::Process();','CTheScripts::Process();\n        Gta2kTutorialUpdate();')
        for signature in ('bool CGame::ShutDown(void)','void CGame::ShutDownForRestart(void)'):
            s=once(s,signature+'\n{',signature+'\n{\n    Gta2kTutorialReset();')
    elif name=='Script.cpp':
        s='#include "IosTutorials.h"\n'+s
        s=once(s,'CTheScripts::Init()\n{','CTheScripts::Init()\n{\n    Gta2kTutorialReset();')
    elif name=='Script6.cpp':
        s='#include "IosTutorials.h"\n#include "Gta2kSettings.h"\n'+s
        site='case COMMAND_LOAD_AND_LAUNCH_MISSION_INTERNAL:\n\t{\n\t\tCollectParameters(&m_nIp, 1);'
        s=once(s,site,site+'\n        if(Gta2kIosTutorials && ScriptParams[0]>=1 && ScriptParams[0]<=2 && Gta2kStartTutorial(ScriptParams[0]-1,true))return 0;')
    elif name=='Radar.cpp':
        s='#include "PoliceRadar.h"\n'+s
        s=once(s,'CRadar::Shutdown()\n{','CRadar::Shutdown()\n{\n    Gta2kPoliceRadarShutdown();')
        s=once(s,'\t\tCVector2D out;\n\t\tCVector2D in = CVector2D(0.0f, 0.0f);','\t\tGta2kDrawPoliceRadar();\n\t\tCVector2D out;\n\t\tCVector2D in = CVector2D(0.0f, 0.0f);')
    return s
