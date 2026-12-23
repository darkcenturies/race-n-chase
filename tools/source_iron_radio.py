"""Add an authored radio without shifting original station or stream indices."""
import re
from tools.source_gameplay_fixes import replace_once

def function_body(s,signature,transform):
    start=s.index(signature);end=s.index('\n}\n',start)+3
    return s[:start]+transform(s[start:end])+s[end:]

def patch_iron_radio(name,s):
    if name=='stream.cpp':
        s='#include "IronRadio.h"\n'+s
        marker='bool CStream::Open(const char* filename, uint32 overrideSampleRate)\n{'
        s=replace_once(s,marker,marker+'\n\tconst std::string custom=Gta2kRadioAudioFile(filename);filename=custom.c_str();')
        return replace_once(s,'\tif (IsOpened()) return false;','\tif (IsOpened() || strlen(filename)>=sizeof(m_aFilename)) return false;')
    if name=='audio_enums.h':
        s=replace_once(s,'\tRADIO_OFF = 11,','\tRADIO_OFF = 11,\n\tIRON_RADIO = 12,')
        return replace_once(s,'\tTOTAL_STREAMED_SOUNDS,','\tSTREAMED_SOUND_RADIO_IRON,\n\tTOTAL_STREAMED_SOUNDS,')
    if name=='sampman.h':
        # Every supported path table receives the same appended stream index.
        pattern=r'(static char (?:PS2)?StreamedNameTable\[\]\[25\]\s*=\s*\{)(.*?)(\};)'
        def append(m):return m[1]+m[2].rstrip()+',\n    "AUDIO\\\\IRON.MP3"\n'+m[3]
        s,count=re.subn(pattern,append,s,flags=re.S)
        if count!=3:raise ValueError('Pinned streamed filename tables differ')
        return s
    if name=='sampman_oal.cpp':
        # Legacy cache sizes and modded-radio lengths must not cause zero
        # modulo or stale station timelines. Keep the original cache untouched.
        s=replace_once(s,'FILE *cacheFile = fcaseopen("audio\\\\sound.cache", "rb");','FILE *cacheFile = nil; // Recompute stream lengths from active assets.')
        s=replace_once(s,'cacheFile = fcaseopen("audio\\\\sound.cache", "wb");','cacheFile = nil; // Do not rewrite the owner\'s original audio cache.')
        return replace_once(s,'\t\t\t} else\n\t\t\t\tUSERERROR("Can\'t open \'%s\'\\n", StreamedNameTable[i]);','\t\t\t} else if(i!=STREAMED_SOUND_RADIO_IRON)\n\t\t\t\tUSERERROR("Can\'t open \'%s\'\\n", StreamedNameTable[i]);')
    if name=='MusicManager.cpp':
        s='#include "IronRadio.h"\n'+s
        # Streams above 127 cannot travel through the old signed preview byte.
        s=replace_once(s,'\tint8 pRetune;','\tint pRetune;')
        s=replace_once(s,'\tint8 gStreamedSound;\n\tint8 gRetuneCounter;\n','')
        start=s.index('#ifdef RADIO_SCROLL_TO_PREV_STATION',s.index('cMusicManager::DisplayRadioStationName()'))
        end=s.index('\t\twchar *string;',start)
        s=s[:start]+'''        if(curRadio==STREAMED_SOUND_RADIO_POLICE)return;
        pRetune=Gta2kNextRadioStation(Gta2kRadioStation(curRadio),gNumRetunePresses,SampleManager.IsMP3RadioChannelAvailable());

'''+s[end:]
        s=replace_once(s,'\t\tcase HEAD_RADIO: string = TheText.Get("FEA_FM0"); break;','\t\tcase IRON_RADIO: string = const_cast<wchar*>(Gta2kIronRadioName()); break;\n\t\tcase HEAD_RADIO: string = TheText.Get("FEA_FM0"); break;')
        s=function_body(s,'cMusicManager::GetCarTuning()',lambda body:replace_once(body,'return veh->m_nRadioStation;','if(veh->m_nRadioStation==IRON_RADIO && !Gta2kIronRadioAvailable())veh->m_nRadioStation=RADIO_OFF;\n\treturn Gta2kRadioStream(veh->m_nRadioStation);'))
        signature='cMusicManager::GetNextCarTuning()'
        start=s.index(signature);end=s.index('\n}\n',start)+3
        s=s[:start]+signature+'''
{
    CVehicle *veh=FindPlayerVehicle();
    if(!veh)return RADIO_OFF;
    if(UsesPoliceRadio(veh))return POLICE_RADIO;
    veh->m_nRadioStation=Gta2kNextRadioStation(veh->m_nRadioStation,gNumRetunePresses,SampleManager.IsMP3RadioChannelAvailable());
    gNumRetunePresses=0;
    return Gta2kRadioStream(veh->m_nRadioStation);
}
'''+s[end:]
        s=s.replace('m_nNextTrack < RADIO_OFF','(m_nNextTrack < RADIO_OFF || m_nNextTrack==STREAMED_SOUND_RADIO_IRON)')
        s=s.replace('m_nNextTrack >= RADIO_OFF','(m_nNextTrack >= RADIO_OFF && m_nNextTrack!=STREAMED_SOUND_RADIO_IRON)')
        s=s.replace('m_nNextTrack < NUM_RADIOS','Gta2kIsRadioStream(m_nNextTrack)').replace('m_nNextTrack<NUM_RADIOS','Gta2kIsRadioStream(m_nNextTrack)')
        s=s.replace('FindPlayerVehicle()->m_nRadioStation = m_nNextTrack;','FindPlayerVehicle()->m_nRadioStation = Gta2kRadioStation(m_nNextTrack);')
        s=function_body(s,'cMusicManager::GetRadioInCar(void)',lambda b:b.replace('return m_nRadioInCar;','return Gta2kRadioStation(m_nRadioInCar);'))
        s=function_body(s,'cMusicManager::SetRadioInCar(uint32 station)',lambda b:b.replace('m_nRadioInCar = station;','m_nRadioInCar = Gta2kRadioStream(station);'))
        s=replace_once(s,'m_aTracks[i].m_nPosition = pos * AudioManager.m_anRandomTable[i % 5] % m_aTracks[i].m_nLength;','m_aTracks[i].m_nPosition = m_aTracks[i].m_nLength ? pos * AudioManager.m_anRandomTable[i % 5] % m_aTracks[i].m_nLength : 0;')
        # Defensive support for an optional asset missing after installation.
        s=replace_once(s,'\tuint32 pos = m_aTracks[track].m_nPosition;','\tif(track>=TOTAL_STREAMED_SOUNDS || !m_aTracks[track].m_nLength)return 0;\n\tuint32 pos = m_aTracks[track].m_nPosition;')
        return s
    if name=='Frontend.cpp':
        s='#include "IronRadio.h"\n#include "EarlyRadioArt.h"\n'+s
        s=replace_once(s,'\t\tif (m_PrefsRadioStation > USERTRACK)\n\t\t\tm_PrefsRadioStation = CGeneral::GetRandomNumber()','\t\tif (m_PrefsRadioStation > USERTRACK && m_PrefsRadioStation!=RADIO_OFF && m_PrefsRadioStation!=IRON_RADIO)\n\t\t\tm_PrefsRadioStation = CGeneral::GetRandomNumber()')
        s=replace_once(s,'\t} else if (m_PrefsRadioStation > CHATTERBOX)\n\t\tm_PrefsRadioStation = CGeneral::GetRandomNumber()', '\t} else if (m_PrefsRadioStation > CHATTERBOX && m_PrefsRadioStation!=RADIO_OFF && m_PrefsRadioStation!=IRON_RADIO)\n\t\tm_PrefsRadioStation = CGeneral::GetRandomNumber()')
        marker='    const char* stockRadio[]='
        start=s.index(marker);end=s.index('\n    }',start)+len('\n    }')
        s=s[:end]+'\n    Gta2kEarlyRadioArt(m_aFrontEndRadioSprites);'+s[end:]
        s=s.replace('DMAudio.PlayFrontEndTrack(m_PrefsRadioStation, TRUE);','DMAudio.PlayFrontEndTrack(Gta2kRadioStream(m_PrefsRadioStation), TRUE);')
        s=s.replace('DMAudio.PlayFrontEndTrack(m_PrefsRadioStation,TRUE);','DMAudio.PlayFrontEndTrack(Gta2kRadioStream(m_PrefsRadioStation),TRUE);')
        s=replace_once(s,'\t\t\t\tif (m_PrefsRadioStation > USERTRACK)\n\t\t\t\t\tbreak;','''                if(m_PrefsRadioStation==IRON_RADIO){rightText=const_cast<wchar*>(Gta2kIronRadioName());break;}
                if(m_PrefsRadioStation==RADIO_OFF){rightText=TheText.Get("FEA_FMN");break;}
\t\t\t\tif (m_PrefsRadioStation > USERTRACK)
\t\t\t\t\tbreak;''')
        old='\t\t\t\t\t++m_PrefsRadioStation;'
        start=s.index(old);end=s.index('\t\t\t\t\tSaveSettings();',start)
        s=s[:start]+'\t\t\t\t\tm_PrefsRadioStation=Gta2kNextRadioStation(m_PrefsRadioStation,1,DMAudio.IsMP3RadioChannelAvailable());\n'+s[end:]
        start=s.index('\t\t\t\tm_PrefsRadioStation += changeValueBy;');end=s.index('\t\t\t\tSaveSettings();',start)
        s=s[:start]+'''                m_PrefsRadioStation=Gta2kNextRadioStation(m_PrefsRadioStation,changeValueBy,DMAudio.IsMP3RadioChannelAvailable());
                DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_SETTING_CHANGE,0);
'''+s[end:]
        s=replace_once(s,'Gta2kRadioOffIcon(m_aFrontEndRadioSprites[10]);','Gta2kRadioOffIcon(m_aFrontEndRadioSprites[10]);\n    Gta2kIronRadioLoad();')
        marker='\t\t\t\tnextYToUse += 70.0f;'
        if s.count(marker)!=1:raise ValueError('Pinned radio row differs')
        # Use a second short row rather than crowd the original nine logos.
        s=s.replace(marker,'''                if(Gta2kIronRadioAvailable()){
                    ProcessRadioIcon(Gta2kRadioIcon(IRON_RADIO,m_aFrontEndRadioSprites),MENU_X_LEFT_ALIGNED(30.f),MENU_Y(headerHeight+nextYToUse+64.f),IRON_RADIO,HOVEROPTION_RADIO_IRON);
                    nextYToUse+=64.f;
                }
'''+marker)
        marker='if (m_nHoverOption >= HOVEROPTION_RADIO_0 && m_nHoverOption <= HOVEROPTION_RADIO_9)'
        s=replace_once(s,marker,'if ((m_nHoverOption >= HOVEROPTION_RADIO_0 && m_nHoverOption <= HOVEROPTION_RADIO_9) || m_nHoverOption==HOVEROPTION_RADIO_IRON)')
        s=replace_once(s,'m_PrefsRadioStation = m_nHoverOption - HOVEROPTION_RADIO_0;','m_PrefsRadioStation = m_nHoverOption==HOVEROPTION_RADIO_IRON?IRON_RADIO:m_nHoverOption-HOVEROPTION_RADIO_0;')
        s=replace_once(s,'\tfor (int i = 0; i < NUM_RADIOS + 1; ++i)\n\t\tm_aFrontEndRadioSprites[i].Delete();','\tGta2kIronRadioDelete();\n\tfor (int i = 0; i < NUM_RADIOS + 1; ++i)\n\t\tm_aFrontEndRadioSprites[i].Delete();')
        return s
    if name=='Frontend.h':
        # A separate hover identifier avoids pretending police/OFF are icons.
        return replace_once(s,'\tHOVEROPTION_RADIO_9,','\tHOVEROPTION_RADIO_9,\n\tHOVEROPTION_RADIO_IRON,')
    if name=='Game.cpp':
        s='#include "IronRadio.h"\n'+s
        return replace_once(s,'void CGame::ShutdownRenderWare(void)\n{','void CGame::ShutdownRenderWare(void)\n{\n    Gta2kIronRadioDelete();')
    return s
