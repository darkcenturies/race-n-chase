"""Pause ownership and loading/FPS overlays over copied native state."""
from tools.source_graphics_tweaks import one

def patch(files):
    path='src/core/Game.cpp';s='#include "HudHost.h"\n'+files[path].decode('utf8')
    a=s.index('void CGame::Process(void)');b=s.index('FrontEndMenuManager.Process();',a);b=s.index('\tPOP_MEMID();',b)+len('\tPOP_MEMID();')
    s=s[:b]+'\n    Re3CampaignPauseUpdate();'+s[b:]
    for marker in ('bool CGame::ShutDown(void)\n{','void CGame::ShutDownForRestart(void)\n{'):
        s=one(s,marker,marker+'\n    Re3CampaignPauseReset();')
    files[path]=s.encode('utf8')
    path='src/renderer/Hud.cpp';s=files[path].decode('utf8')
    marker='if (m_Message[0] && !m_BigMessage[2][0] && (FrontEndMenuManager.m_PrefsShowSubtitles == 1 || !TheCamera.m_WideScreenOn)) {'
    a=s.index(marker);b=s.index('#ifdef XBOX_SUBTITLES',a);end=s.index('#endif // #ifdef XBOX_SUBTITLES',b)+len('#endif // #ifdef XBOX_SUBTITLES')
    section=s[a:b].replace('SCREEN_SCALE_X_PC(0.48f)','SCREEN_SCALE_X_PC(0.495f)')
    s=s[:a]+section+'if(!Re3DrawCampaignSubtitle(m_Message)){\n'+s[b:end]+'\n            }'+s[end:]
    for width in ('229.0f','200.0f'):
        marker='CFont::SetWrapx(SCREEN_SCALE_X('+width+') + SCREEN_SCALE_X(26.0f) - SCREEN_SCALE_X_FIX(4.0f));'
        s=one(s,marker,'CFont::SetWrapx(Re3CampaignHelpWrap(SCREEN_SCALE_X('+width+') + SCREEN_SCALE_X(26.0f) - SCREEN_SCALE_X_FIX(4.0f)));')
    files[path]=s.encode('utf8')
    path='src/core/main.cpp';s='#include "HudHost.h"\n'+files[path].decode('utf8')
    a=s.index('LoadingScreen(const char *');b=s.index('\n}\n',a);section=s[a:b]
    section=one(section,'\t\tif(str1){\n\t\t\tNumberOfChunksLoaded += 1;','\t\tif(str1)NumberOfChunksLoaded+=1;\n        if(!Re3DrawCampaignLoading(NumberOfChunksLoaded/TOTALNUMCHUNKS) && str1){')
    s=s[:a]+section+s[b:]
    a=s.index('LoadingIslandScreen(const char *');b=s.index('\tCFont::DrawFonts();',a)
    s=s[:b]+'\tRe3DrawCampaignLoading(0.f);\n'+s[b:]
    s=one(s,'\tCHud::DrawAfterFade();','\tCHud::DrawAfterFade();\n    Re3DrawCampaignOverlay();')
    files[path]=s.encode('utf8')
