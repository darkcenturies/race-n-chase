"""Reserve one generic native stream; campaign station/art policy lives in .val."""
from pathlib import Path
from tools.source_graphics_tweaks import one
from tools.source_iron_radio import patch_iron_radio
ROOT=Path(__file__).resolve().parents[1]

def names(s):
    for before,after in (
        ('#include "IronRadio.h"','#include "RadioHost.h"'),
        ('STREAMED_SOUND_RADIO_IRON','STREAMED_SOUND_MOD_RADIO0'),('IRON_RADIO','MOD_RADIO0'),
        ('Gta2kIronRadioAvailable','Re3CampaignRadioAvailable'),('Gta2kNextRadioStation','Re3CampaignNextRadioStation'),
        ('Gta2kRadioStream','Re3CampaignRadioStream'),('Gta2kRadioStation','Re3CampaignRadioStation'),
        ('Gta2kIsRadioStream','Re3CampaignIsRadioStream'),('Gta2kIronRadioName','Re3CampaignRadioName')):
        s=s.replace(before,after)
    return s

def patch(files):
    files['src/extras/CampaignRadioDial.h']=(ROOT/'src/source/CampaignRadioDial.h').read_bytes()
    for name in ('RadioHost.h','RadioHost.cpp','RadioService.h'):
        files['src/extras/'+name]=(ROOT/'src/mod_api'/name).read_bytes()
    for path in ('src/audio/audio_enums.h','src/audio/sampman.h','src/audio/MusicManager.cpp'):
        s=names(patch_iron_radio(Path(path).name,files[path].decode('latin1')))
        s=s.replace('AUDIO\\\\IRON.MP3','AUDIO\\\\MODRAD0.MP3')
        if path.endswith('MusicManager.cpp'):
            marker='\t\twchar *string;'
            s=one(s,marker,marker+'''
        const auto* dialName=Re3CampaignDialName(pRetune);
        if(dialName)string=const_cast<wchar*>(dialName);
        else''')
            s=one(s,'#ifdef EX_RADIO_ICONS // Draw radio icons in the game',
                  '#ifdef EX_RADIO_ICONS // Draw radio icons in the game\n        if(pRetune>=NUM_RADIOS && pRetune!=RADIO_OFF)return;')
            marker='\treturn Re3CampaignRadioStream(veh->m_nRadioStation);'
            s=one(s,marker,'''    if(Re3CampaignRadioDialActive())
        veh->m_nRadioStation=Re3CampaignValidRadioStation(veh->m_nRadioStation,
            Re3CampaignVehicleRadioPreset(veh->GetModelIndex()));
'''+marker)
            s=one(s,'\t\t\tveh->m_nRadioStation = station;',
                  '\t\t\tveh->m_nRadioStation = Re3CampaignValidRadioStation(station, Re3CampaignVehicleRadioPreset(veh->GetModelIndex()));')
            s=one(s,'\t\t\tm_nNextTrack = m_nRadioStationScript;',
                  '''            const auto station=Re3CampaignValidRadioStation(m_nRadioStationScript,
                Re3CampaignVehicleRadioPreset(FindPlayerVehicle()->GetModelIndex()));
            m_nNextTrack=Re3CampaignRadioStream(station);''')
            s=one(s,'m_aTracks[m_nNextTrack].m_nPosition = m_nRadioPosition;',
                  'm_aTracks[m_nNextTrack].m_nPosition = m_aTracks[m_nNextTrack].m_nLength ? m_nRadioPosition % m_aTracks[m_nNextTrack].m_nLength : 0;')
            s=one(s,'m_nRadioPosition = pos == -1 ? -1 : pos % m_aTracks[station].m_nLength;',
                  'm_nRadioPosition = pos == -1 || !m_aTracks[station].m_nLength ? -1 : pos % m_aTracks[station].m_nLength;')
            s=one(s,'if (SampleManager.IsMP3RadioChannelAvailable()\n\t\t\t&& m_nNextTrack != STREAMED_SOUND_RADIO_MP3_PLAYER',
                  'if (!Re3CampaignRadioDialActive() && SampleManager.IsMP3RadioChannelAvailable()\n\t\t\t&& m_nNextTrack != STREAMED_SOUND_RADIO_MP3_PLAYER')
            s=one(s,'if (veh->m_nRadioStation == USERTRACK && !SampleManager.IsMP3RadioChannelAvailable())',
                  'if (!Re3CampaignRadioDialActive() && veh->m_nRadioStation == USERTRACK && !SampleManager.IsMP3RadioChannelAvailable())')
            s=one(s,'if(veh->m_nRadioStation==MOD_RADIO0 && !Re3CampaignRadioAvailable())',
                  'if(!Re3CampaignRadioDialActive() && veh->m_nRadioStation==MOD_RADIO0 && !Re3CampaignRadioAvailable())')
        files[path]=s.encode('latin1')
    path='src/vehicles/Vehicle.cpp'
    s='#include "RadioHost.h"\n'+files[path].decode('latin1')
    s=one(s,'CVehicle::SetModelIndex(uint32 id)\n{\n\tCEntity::SetModelIndex(id);',
          '''CVehicle::SetModelIndex(uint32 id)
{
    const bool firstModel=GetModelIndex()==-1;
    CEntity::SetModelIndex(id);
    if(firstModel && Re3CampaignRadioDialActive())
        m_nRadioStation=Re3CampaignVehicleRadioPreset(id);''')
    files[path]=s.encode('latin1')
    path='src/vehicles/Boat.cpp'
    s='#include "RadioHost.h"\n'+files[path].decode('latin1')
    s=one(s,'CBoat::SetModelIndex(uint32 id)\n{\n\tCEntity::SetModelIndex(id);',
          '''CBoat::SetModelIndex(uint32 id)
{
    const bool firstModel=GetModelIndex()==-1;
    CEntity::SetModelIndex(id);
    if(firstModel && Re3CampaignRadioDialActive())
        m_nRadioStation=Re3CampaignVehicleRadioPreset(id);''')
    files[path]=s.encode('latin1')
    path='src/peds/Ped.cpp'
    s='#include "RadioHost.h"\n'+files[path].decode('latin1')
    s=one(s,'CPed::SetRadioStation(void)\n{',
          'CPed::SetRadioStation(void)\n{\n    if(Re3CampaignRadioDialActive())return;')
    files[path]=s.encode('latin1')
    path='src/audio/oal/stream.cpp'
    if path not in files:
        matches=[p for p in files if p.startswith('src/') and p.endswith('/stream.cpp')]
        if len(matches)!=1:raise ValueError('Native OpenAL stream source differs')
        path=matches[0]
    s='#include "RadioHost.h"\n#include <cstring>\n#include <string>\n'+files[path].decode('latin1')
    marker='bool CStream::Open(const char* filename, uint32 overrideSampleRate)\n{'
    s=one(s,marker,marker+'''
    if(!filename)return false;
    if(!std::strcmp(filename,"AUDIO\\\\MODRAD0.MP3") || !std::strcmp(filename,"AUDIO/MODRAD0.MP3")){
        filename=Re3CampaignRadioFile();if(!filename)return false;
    } else if(const auto* station=Re3CampaignDialAudioFile(filename)){
        filename=station;
    }
''')
    stream_start=s.index('bool CStream::Open(')
    start=s.index('// Be case-insensitive on linux',stream_start)
    end=s.index('\n\tif ( m_pSoundFile && m_pSoundFile->IsOpened() )',start)
    opening=s[start:end]
    split=opening.index('\tDEV("Stream')
    decoder=opening[split:].replace('m_aFilename','streamPath')
    for ext in ('.wav','.mp3','.vb','.opus'):
        decoder=one(decoder,f'&streamPath[strlen(streamPath) - strlen("{ext}")]', 'extension')
    s=s[:start]+'''    std::string resolved(filename);
#if !defined(_WIN32)
    if(char* real=casepath(filename)){
        resolved=real;
        free(real);
    }
#endif
    const char* streamPath=resolved.c_str();
    const char* extension=std::strrchr(streamPath,'.');
    if(!extension)return false;

'''+decoder+s[end:]
    header=path.replace('stream.cpp','stream.h')
    content=files[header].decode('latin1')
    files[header]=one(content,'\tchar     m_aFilename[128];\n','').encode('latin1')
    files[path]=s.encode('latin1')
    path='src/audio/sampman_oal.cpp';s='#include "RadioHost.h"\n'+files[path].decode('latin1')
    a=s.index('#ifdef AUDIO_CACHE\n\tFILE *cacheFile');b=s.index('\t\tif ( !InitialiseSampleBanks()',a)
    # Keep the inherited cache size and decode the registered stream separately.
    # An old cache cannot disable the addon or force a scan of every story voice.
    section=s[a:b].replace('TOTAL_STREAMED_SOUNDS','STREAMED_SOUND_MOD_RADIO0')
    section=one(section,'cacheFile = fcaseopen("audio\\\\sound.cache", "wb");',
                'cacheFile = Re3CampaignRadioDialActive() ? nullptr : fcaseopen("audio\\\\sound.cache", "wb");')
    s=s[:a]+section+'''        if(const auto* path=Re3CampaignRadioFile()){
            if(aStream[0] && aStream[0]->Open(path)){
                nStreamLength[STREAMED_SOUND_MOD_RADIO0]=aStream[0]->GetLengthMS();aStream[0]->Close();
            }
        }
        // The stock position cache has the original broadcasts' durations.
        for(int station=0;station<8;++station){
            const auto* path=Re3CampaignDialAudioFileForStation(station);
            if(path && aStream[0] && aStream[0]->Open(path)){
                nStreamLength[station]=aStream[0]->GetLengthMS();
                aStream[0]->Close();
            }
        }
'''+s[b:];files[path]=s.encode('latin1')
    path='src/core/Frontend.h';s=files[path].decode('latin1');s=one(s,'\tHOVEROPTION_RADIO_9,','\tHOVEROPTION_RADIO_9,\n\tHOVEROPTION_MOD_RADIO0,');files[path]=s.encode('latin1')
    path='src/core/Frontend.cpp';s='#include "RadioHost.h"\n'+files[path].decode('latin1')
    for original in ('m_PrefsRadioStation > USERTRACK','m_PrefsRadioStation > CHATTERBOX'):
        # Preserve stable OFF/addon save values when native options are loaded.
        a=s.index('CMenuManager::LoadSettings()');b=s.index('\n}\n',a)
        body=s[a:b].replace(original,original+' && m_PrefsRadioStation!=RADIO_OFF && m_PrefsRadioStation!=MOD_RADIO0');s=s[:a]+body+s[b:]
    s=s.replace('DMAudio.PlayFrontEndTrack(m_PrefsRadioStation, TRUE);','DMAudio.PlayFrontEndTrack(Re3CampaignRadioStream(m_PrefsRadioStation), TRUE);')
    s=s.replace('DMAudio.PlayFrontEndTrack(m_PrefsRadioStation,TRUE);','DMAudio.PlayFrontEndTrack(Re3CampaignRadioStream(m_PrefsRadioStation),TRUE);')
    s=s.replace('DMAudio.PlayFrontEndTrack(Re3CampaignRadioStream(m_PrefsRadioStation), TRUE);',
                'if(Re3CampaignRadioDialActive() && m_PrefsRadioStation==RADIO_OFF)DMAudio.StopFrontEndTrack();\n'
                '                else DMAudio.PlayFrontEndTrack(Re3CampaignRadioStream(m_PrefsRadioStation), TRUE);')
    marker='\t\t\t\tif (m_PrefsRadioStation > USERTRACK)\n\t\t\t\t\tbreak;'
    s=one(s,marker,'''                if(const auto* name=Re3CampaignDialName(m_PrefsRadioStation)){rightText=const_cast<wchar*>(name);break;}
                if(m_PrefsRadioStation==MOD_RADIO0){rightText=const_cast<wchar*>(Re3CampaignRadioName());break;}
                if(m_PrefsRadioStation==RADIO_OFF){rightText=TheText.Get("FEA_FMN");break;}
'''+marker)
    a=s.index('\t\t\t\t\t++m_PrefsRadioStation;');b=s.index('\t\t\t\t\tSaveSettings();',a)
    s=s[:a]+'\t\t\t\t\tm_PrefsRadioStation=Re3CampaignNextRadioStation(m_PrefsRadioStation,1,DMAudio.IsMP3RadioChannelAvailable());\n'+s[b:]
    a=s.index('\t\t\t\tm_PrefsRadioStation += changeValueBy;');b=s.index('\t\t\t\tSaveSettings();',a)
    s=s[:a]+'''                m_PrefsRadioStation=Re3CampaignNextRadioStation(m_PrefsRadioStation,changeValueBy,DMAudio.IsMP3RadioChannelAvailable());
                DMAudio.PlayFrontEndSound(SOUND_FRONTEND_MENU_SETTING_CHANGE,0);
'''+s[b:]
    marker='if (m_nHoverOption >= HOVEROPTION_RADIO_0 && m_nHoverOption <= HOVEROPTION_RADIO_9)'
    s=one(s,marker,'if ((m_nHoverOption >= HOVEROPTION_RADIO_0 && m_nHoverOption <= HOVEROPTION_RADIO_9) || m_nHoverOption==HOVEROPTION_MOD_RADIO0)')
    s=one(s,'m_PrefsRadioStation = m_nHoverOption - HOVEROPTION_RADIO_0;', '''m_PrefsRadioStation=m_nHoverOption==HOVEROPTION_MOD_RADIO0
                    ? (Re3CampaignRadioDialActive() ? RADIO_OFF : MOD_RADIO0)
                    : m_nHoverOption-HOVEROPTION_RADIO_0;''')
    a=s.index('#ifdef EX_RADIO_ICONS // Draw radio icons in the menu');b=s.index('\n\t\t\t\tnextYToUse += 70.0f;',a)
    s=s[:a]+'if(!Re3CampaignRadioRow(*this,headerHeight+nextYToUse)){\n'+s[a:b]+'\n                }'+s[b:]
    files[path]=s.encode('latin1')
