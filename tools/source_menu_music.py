"""Connect optional menu/loading music to the native stream lifecycle."""
def patch_menu_music(name,source):
    if name=='MusicManager.cpp':
        marker='\tif (m_nMusicMode == MUSICMODE_CUTSCENE) {'
        if source.count(marker)!=1:raise ValueError('Pinned music service differs')
        source=source.replace(marker,'''    const bool menuMusicEligible=m_nMusicMode==MUSICMODE_FRONTEND && FrontEndMenuManager.GetIsMenuActive();
    // Merely opening Audio or hovering Radio must not replace the song.
    // An explicitly started native preview owns a radio track instead.
    const bool radioPreview=menuMusicEligible && !Gta2kMenuMusicOwnsStream() && m_nNextTrack<NUM_RADIOS;
    if(menuMusicEligible && !radioPreview && !Gta2kMenuMusicOwnsStream() && m_nNextTrack<NUM_RADIOS && SampleManager.IsStreamPlaying()){
        m_aTracks[m_nNextTrack].m_nPosition=SampleManager.GetStreamedFilePosition();
        m_aTracks[m_nNextTrack].m_nLastPosCheckTimer=CTimer::GetTimeInMillisecondsPauseMode();
    }
    if(Gta2kServiceMenuMusic(menuMusicEligible,radioPreview)){
        m_nNextTrack=NO_TRACK;m_nPlayingTrack=NO_TRACK;
        return;
    }
'''+marker)
        marker='\tif (mode2 != m_nMusicMode || mode == MUSICMODE_FRONTEND && mode2 == MUSICMODE_FRONTEND) {'
        if source.count(marker)!=1:raise ValueError('Pinned music mode transition differs')
        source=source.replace(marker,'''    if (mode2==m_nMusicMode && mode2==MUSICMODE_FRONTEND && Gta2kMenuMusicOwnsStream())return;
'''+marker)
        source=source.replace('#include "common.h"','#include "common.h"\n#include "Gta2kSettings.h"\n#include "MenuMusic.h"\n#include "Frontend.h"',1)
    elif name=='Frontend.cpp':
        source='#include "MenuMusic.h"\n'+source
        start=source.index('CMenuManager::ThingsToDoBeforeGoingBack()')
        end=source.index('CMenuManager::GetPreviousPageOption()',start)
        cleanup=source[start:end]
        assert cleanup.count('DMAudio.StopFrontEndTrack();')==1
        cleanup=cleanup.replace('DMAudio.StopFrontEndTrack();',
            'if (!Gta2kMenuMusicOwnsStream()) DMAudio.StopFrontEndTrack();')
        source=source[:start]+cleanup+source[end:]
        marker='ChangeScreen(MENUPAGE_SOUND_SETTINGS, 0, true, true);\n\t\t\t\t\tDMAudio.PlayFrontEndTrack(m_PrefsRadioStation, TRUE);'
        if source.count(marker)!=1:raise ValueError('Pinned Audio menu entry differs')
        source=source.replace(marker,'ChangeScreen(MENUPAGE_SOUND_SETTINGS, 0, true, true);\n\t\t\t\t\tif (!Gta2kMenuMusicOwnsStream()) DMAudio.PlayFrontEndTrack(m_PrefsRadioStation, TRUE);')
        for condition in ('if (bbNames[curBottomBarOption].screenId == MENUPAGE_SOUND_SETTINGS)',):
            if source.count(condition)!=2:raise ValueError('Pinned Audio tab entries differ')
            source=source.replace(condition,condition[:-1]+' && !Gta2kMenuMusicOwnsStream())')
    elif name=='main.cpp':
        source='#include "MenuMusic.h"\n'+source
        marker='LoadingScreen(const char *str1, const char *str2, const char *splashscreen)\n{'
        if source.count(marker)!=1:raise ValueError('Pinned loading-screen service differs')
        source=source.replace(marker,marker+'\n\tGta2kServiceLoadingMusic();')
    elif name=='sampman_oal.cpp':
        source='#include "MenuMusic.h"\n'+source
        marker='\taStream[nStream]->Close();'
        source=source.replace(marker,'\tif(nStream==0)Gta2kMenuMusicStreamClosed();\n'+marker)
        marker='\t\tCStream *stream = aStream[nStream];\n\n\t\tstream->Close();'
        if source.count(marker)!=1:raise ValueError('Pinned preloaded stream close differs')
        source=source.replace(marker,'\t\tif(nStream==0)Gta2kMenuMusicStreamClosed();\n'+marker)
        marker='\tCStream *stream = aStream[nStream];\n\t\n\tstream->Close();'
        if source.count(marker)!=1:raise ValueError('Pinned stream stop differs')
        source=source.replace(marker,'\tif(nStream==0)Gta2kMenuMusicStreamClosed();\n'+marker)
    return source
