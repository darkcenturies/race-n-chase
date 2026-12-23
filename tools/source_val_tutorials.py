"""Exact tutorial VM body gates and state-preserving native preview rendering."""
from pathlib import PurePosixPath
from tools.source_ios_tutorials import patch_ios_tutorials

def once(s,old,new):
    if s.count(old)!=1:raise ValueError('Tutorial integration point differs: '+old[:80])
    return s.replace(old,new)

def patch(files):
    for path,data in tuple(files.items()):
        if not path.startswith('src/'):continue
        name=PurePosixPath(path).name;s=data.decode('latin1')
        if name in {'Game.cpp','Script.cpp','Script6.cpp'}:
            s=patch_ios_tutorials(name,s).replace('IosTutorials.h','TutorialHost.h').replace('#include "Gta2kSettings.h"\n','')
            for old,new in [('Gta2kTutorialUpdate','Re3TutorialUpdate'),('Gta2kTutorialReset','Re3TutorialReset'),('Gta2kStartTutorial','Re3TutorialStart')]:s=s.replace(old,new)
            s=s.replace('Gta2kIosTutorials && ','')
            if name=='Script.cpp':s=once(s,'\tpNew->AddScriptToList(&pActiveScripts);','\tpNew->AddScriptToList(&pActiveScripts);\n    Re3TutorialThread(pNew);')
        elif name=='main.cpp':
            s='#include "TutorialHost.h"\n'+s
            s=once(s,'\tCDarkel::DrawMessages();','\tCDarkel::DrawMessages();\n\tRe3RampagePreviewDraw();')
        elif name=='Darkel.h':
            s=once(s,'\tstatic void DrawMessages(void);','\tstatic void DrawMessages(void);\n\tstatic void RenderPreview(uint32 elapsed,bool passed,int32 limit,int32 kills,wchar* start,wchar* completed);')
        elif name=='Darkel.cpp':
            s=once(s,'#include "Darkel.h"','#include "Darkel.h"\nnamespace {wchar* Re3PreviewPassedText=nullptr;}')
            s=once(s,'TheText.Get("KF_3")','(Re3PreviewPassedText?Re3PreviewPassedText:TheText.Get("KF_3"))')
            s+='''
// Generic retained-renderer capability. Every private frenzy field is restored
// synchronously; the campaign supplies preview timing, counts and both labels.
void CDarkel::RenderPreview(uint32 elapsed,bool passed,int32 limit,int32 kills,wchar* start,wchar* completed){
 const auto oldStatus=Status;const auto oldLimit=TimeLimit;const auto oldTime=TimeOfFrenzyStart;const auto oldKills=KillsNeeded;const auto oldStandard=bStandardSoundAndMessages;auto* oldText=pStartMessage;auto* oldPassed=Re3PreviewPassedText;
 Status=passed?KILLFRENZY_PASSED:KILLFRENZY_ONGOING;TimeLimit=limit;KillsNeeded=kills;bStandardSoundAndMessages=true;pStartMessage=start;TimeOfFrenzyStart=CTimer::GetTimeInMilliseconds()-elapsed;Re3PreviewPassedText=completed;
 DrawMessages();Status=oldStatus;TimeLimit=oldLimit;TimeOfFrenzyStart=oldTime;KillsNeeded=oldKills;bStandardSoundAndMessages=oldStandard;pStartMessage=oldText;Re3PreviewPassedText=oldPassed;
}
'''
        else:continue
        files[path]=s.encode('latin1')
