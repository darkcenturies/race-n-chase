"""Native keyed subtitle attribution and bounded portrait/audio capabilities."""
from pathlib import Path
from tools.source_graphics_tweaks import one
ROOT=Path(__file__).resolve().parents[1]
def patch(files):
    for name in ('DialogueHost.h','DialogueHost.cpp','DialogueService.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    path='src/control/Script.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    for command,next_command in [('PRINT','PRINT_NOW'),('PRINT_NOW','PRINT_SOON'),('PRINT_SOON','CLEAR_PRINTS')]:
        a=s.index('case COMMAND_'+command+':');b=s.index('case COMMAND_'+next_command+':',a)
        part=s[a:b];old='wchar* key = TheText.Get((char*)&CTheScripts::ScriptSpace[m_nIp]);'
        part=one(part,old,'char dialogueKey[9]{};memcpy(dialogueKey,&CTheScripts::ScriptSpace[m_nIp],8);\n\t\t'+old)
        part=one(part,'CollectParameters(&m_nIp, 2);','CollectParameters(&m_nIp, 2);\n        Re3DialogueNote(dialogueKey,key,uint32(ScriptParams[0]));')
        s=s[:a]+part+s[b:]
    files[path]=s.encode()
    path='src/control/Script.cpp';s=files[path].decode()
    a=s.index('case COMMAND_PRINT_BIG:');b=s.index('case COMMAND_PRINT:',a)
    part=one(s[a:b],'{\n','{\n        char openingTitleKey[9]{};memcpy(openingTitleKey,&CTheScripts::ScriptSpace[m_nIp],8);\n')
    part=one(part,'CMessages::AddBigMessage(key, ScriptParams[0], ScriptParams[1] - 1);','if(!Re3DialogueBigMessage(openingTitleKey,uint32(ScriptParams[0]),uint16(ScriptParams[1]-1)))\n            CMessages::AddBigMessage(key, ScriptParams[0], ScriptParams[1] - 1);')
    files[path]=(s[:a]+part+s[b:]).encode()
    path='src/extras/HudHost.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    s=one(s,'bool Re3DrawCampaignSubtitle(const uint16* text){','bool Re3DrawCampaignSubtitle(const uint16* text){\n if(Re3DialogueDraw(text))return true;')
    s=one(s,'void Re3HudReset(){','void Re3HudReset(){Re3DialogueReset();')
    s=one(s,'void Re3HudRendererRelease(){','void Re3HudRendererRelease(){Re3DialogueRelease();')
    files[path]=s.encode()
    path='src/renderer/Hud.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    s=one(s,'void CHud::DrawAfterFade()\n{','void CHud::DrawAfterFade()\n{\n    Re3DialogueTick();')
    files[path]=s.encode()

    path='src/control/Script4.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    a=s.index('case COMMAND_LOAD_MISSION_AUDIO:');b=s.index('case COMMAND_HAS_MISSION_AUDIO_LOADED:',a)
    part=s[a:b];site='DMAudio.PreloadMissionAudio(str);'
    part=one(part,site,'if(Re3DialogueBeforeAudio(this,str))return 1;\n        Re3DialogueAudioLoad(str);\n\t\t'+site);s=s[:a]+part+s[b:]
    a=s.index('case COMMAND_PLAY_MISSION_AUDIO:');b=s.index('case COMMAND_HAS_MISSION_AUDIO_FINISHED:',a)
    part=s[a:b];part=one(part,'DMAudio.PlayLoadedMissionAudio();','if(Re3DialogueBeforePlay(this))return 1;\n        DMAudio.PlayLoadedMissionAudio();\n        Re3DialogueAudioPlay();');s=s[:a]+part+s[b:];s=one(s,'UpdateCompareFlag(DMAudio.IsMissionAudioSampleFinished());','UpdateCompareFlag(Re3DialogueAudioFinished(DMAudio.IsMissionAudioSampleFinished()));');files[path]=s.encode()
    path='src/extras/HudHost.cpp';s=files[path].decode();s=one(s,'void Re3DrawCampaignOverlay(){','void Re3DrawCampaignOverlay(){Re3DialogueOverlay();');files[path]=s.encode()
    path='src/peds/PedAI.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    a=s.index('CPed::SetBeingDraggedFromCar(');b=s.index('void\nCPed::',a)
    part=s[a:b];part=one(part,'\tbUsesCollision = false;','\tRe3DialogueCarjack(this,veh);\n\tbUsesCollision = false;');s=s[:a]+part+s[b:];files[path]=s.encode()

    path='src/animation/CutsceneMgr.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    s=one(s,'pCutsceneObject->SetModelIndex(modelId);','pCutsceneObject->SetModelIndex(modelId);\n    Re3DialoguePhoneActor(pCutsceneObject,modelId);')
    s=one(s,'CCutsceneMgr::DeleteCutsceneData(void)\n{','CCutsceneMgr::DeleteCutsceneData(void)\n{\n    Re3DialoguePhoneClear();');files[path]=s.encode()
    # The recovered INTRO script can skip BET and bypass JB entirely. Its
    # common native handoff, not a particular cutscene cleanup, owns the queue.
    path='src/control/Script6.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    a=s.index('case COMMAND_SET_INTRO_IS_PLAYING:');b=s.index('case COMMAND_SET_PLAYER_HOOKER:',a)
    part=one(s[a:b],'CollectParameters(&m_nIp, 1);','CollectParameters(&m_nIp, 1);\n        Re3DialogueIntroState(ScriptParams[0]!=0);')
    files[path]=(s[:a]+part+s[b:]).encode()
    path='src/core/Cam.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    a=s.index('CCam::Process_FlyBy(');b=s.index('void\nCCam::Process_WheelCam',a)
    part=s[a:b];part=one(part,'\tFOV = PsuedoFOV;','\tFOV = PsuedoFOV;\n    Re3DialoguePhoneCamera(this);');s=s[:a]+part+s[b:];files[path]=s.encode()
    path='src/objects/CutsceneObject.cpp';s='#include "DialogueHost.h"\n'+files[path].decode()
    s=one(s,'\tCObject::Render();','\tCObject::Render();\n    Re3DialoguePhoneRender(this);');files[path]=s.encode()

    # Native D3D9 MSAA leaves partial coverage at rectangles ending exactly on
    # viewport edges. Overscan only the outer letterbox edges by two pixels.
    path='src/core/Camera.cpp';s=files[path].decode()
    a=s.index('CCamera::DrawBordersForWideScreen(void)');b=s.index('bool\nCCamera::IsItTimeForNewcam',a)
    part=s[a:b].replace('CRect(0.0f,','CRect(-2.0f,').replace('SCREEN_WIDTH, 0.0f)','SCREEN_WIDTH+2.0f, -2.0f)').replace('CRect(-2.0f, SCREEN_HEIGHT,','CRect(-2.0f, SCREEN_HEIGHT+2.0f,').replace('SCREEN_WIDTH, SCREEN_HEIGHT -','SCREEN_WIDTH+2.0f, SCREEN_HEIGHT -')
    if part==s[a:b]:raise ValueError('Pinned letterbox draw changed')
    files[path]=(s[:a]+part+s[b:]).encode()
