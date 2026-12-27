#include "common.h"
#include "BuskerSoundHost.h"
#include "BuskerHost.h"
#include "Camera.h"
#include "Frontend.h"
#include "Timer.h"
#include <queue>
#include <mutex>
#include "oal/stream.h"
#include <AL/alc.h>
#include <memory>
#include <fstream>
#include <vector>
#include <algorithm>
#include <cstring>
#include <chrono>
#include <cmath>
double Re3BuskerPlaybackNow(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
namespace {
ALuint sources[2]{},buffers[NUM_STREAMBUFFERS]{},voiceSource=0,voiceBuffer=0;
std::unique_ptr<CStream> song;Re3BuskerAudioAssets assets{};bool searched=false,failed=false,audible=false;CVector voicePosition,origin;
Re3CharacterVector Copy(const CVector& p){return {p.x,p.y,p.z};}
void FindFiles(){if(searched)return;searched=true;const auto* api=Re3BuskerApi();if(!api||!api->audio_assets(api->user,&assets))assets={};assets.song[sizeof(assets.song)-1]=0;assets.voice[sizeof(assets.voice)-1]=0;}
bool OpenSong(){FindFiles();if(failed||!assets.song[0]||!alcGetCurrentContext())return false;if(song&&song->IsOpened())return true;
    if(!sources[0]){alGenSources(2,sources);alGenBuffers(NUM_STREAMBUFFERS,buffers);for(auto id:sources){alSourcei(id,AL_SOURCE_RELATIVE,AL_TRUE);alSourcef(id,AL_ROLLOFF_FACTOR,0);alSourcef(id,AL_GAIN,0);}if(!song)song=std::make_unique<CStream>(sources,buffers);}
    if(!song->Open(assets.song)||!song->Setup()){song->Close();failed=true;return false;}song->SetLoopCount(assets.loops);song->SetVolume(0);song->Start();return true;
}
bool LoadVoice(){FindFiles();if(voiceBuffer)return true;if(!assets.voice[0]||!alcGetCurrentContext())return false;
    // Native decoder capability accepts bounded mono PCM16 RIFF data.
    std::ifstream input(assets.voice,std::ios::binary);char tag[4];uint32 size=0;input.read(tag,4);input.read(reinterpret_cast<char*>(&size),4);
    if(!input||std::memcmp(tag,"RIFF",4)||size>2*1024*1024)return false;input.read(tag,4);if(!input||std::memcmp(tag,"WAVE",4))return false;
    uint16 format=0,channels=0,bits=0;uint32 rate=0;std::vector<char> pcm;
    while(input.read(tag,4)&&input.read(reinterpret_cast<char*>(&size),4)){if(size>2*1024*1024)return false;std::vector<char> chunk(size);input.read(chunk.data(),size);if(!input)return false;
        if(!std::memcmp(tag,"fmt ",4)&&size>=16){std::memcpy(&format,chunk.data(),2);std::memcpy(&channels,chunk.data()+2,2);std::memcpy(&rate,chunk.data()+4,4);std::memcpy(&bits,chunk.data()+14,2);}else if(!std::memcmp(tag,"data",4))pcm=std::move(chunk);if(size&1)input.ignore(1);
    }
    if(format!=1||channels!=1||bits!=16||rate<8000||rate>48000||pcm.empty()||(pcm.size()&1))return false;
    alGenBuffers(1,&voiceBuffer);alBufferData(voiceBuffer,AL_FORMAT_MONO16,pcm.data(),ALsizei(pcm.size()),rate);alGenSources(1,&voiceSource);alSourcei(voiceSource,AL_BUFFER,voiceBuffer);alSourcei(voiceSource,AL_SOURCE_RELATIVE,AL_TRUE);alSourcef(voiceSource,AL_ROLLOFF_FACTOR,0);
    if(alGetError()==AL_NO_ERROR)return true;if(voiceSource)alDeleteSources(1,&voiceSource);if(voiceBuffer)alDeleteBuffers(1,&voiceBuffer);voiceSource=voiceBuffer=0;return false;
}
bool Mix(Re3BuskerAudioMix& mix){const auto* api=Re3BuskerApi();if(!api)return false;ALint state=0;if(voiceSource)alGetSourcei(voiceSource,AL_SOURCE_STATE,&state);
    const Re3BuskerAudioFrame frame{sizeof(frame),audible?1u:0u,state==AL_PLAYING?1u:0u,Re3BuskerPlaybackNow(),song&&song->IsOpened()?song->GetLengthMS()*.001:0.,CTimer::GetTimeStep(),float(CMenuManager::m_PrefsMusicVolume),float(CMenuManager::m_PrefsSfxVolume),Copy(TheCamera.GetPosition()),Copy(TheCamera.GetRight()),Copy(TheCamera.GetForward()),Copy(origin),Copy(voicePosition)};
    if(!api->audio_mix(api->user,&frame,&mix))return false;const float values[]={mix.song_gain,mix.voice_gain,mix.left_x,mix.right_x,mix.song_z,mix.voice_x,mix.voice_z};for(float value:values)if(!std::isfinite(value))return false;return true;
}
void VoiceMix(const Re3BuskerAudioMix& mix){alSource3f(voiceSource,AL_POSITION,mix.voice_x,0,mix.voice_z);alSourcef(voiceSource,AL_GAIN,std::clamp(mix.voice_gain,0.f,1.f));}
}
void Re3BuskerAudioUpdate(bool active,const CVector& position){try{if(!active){Re3BuskerAudioStop();return;}audible=true;origin=position;const bool opened=OpenSong();Re3BuskerAudioMix mix{};if(!Mix(mix))return;
    if(opened){song->SetPause(false);song->Update();song->SetGain(std::clamp(mix.song_gain,0.f,1.f));alSource3f(sources[0],AL_POSITION,mix.left_x,0,mix.song_z);alSource3f(sources[1],AL_POSITION,mix.right_x,0,mix.song_z);}if(voiceSource)VoiceMix(mix);
}catch(...){Re3BuskerAudioStop();}}
void Re3BuskerThanks(const CVector& position){try{if(!LoadVoice())return;voicePosition=position;Re3BuskerAudioMix mix{};if(!Mix(mix))return;VoiceMix(mix);alSourceRewind(voiceSource);alSourcePlay(voiceSource);}catch(...){}}
void Re3BuskerAudioStop(){audible=false;const auto* api=Re3BuskerApi();if(api)api->audio_stop(api->user,Re3BuskerPlaybackNow(),0);if(song&&song->IsOpened())song->SetPause(true);if(voiceSource&&alcGetCurrentContext())alSourceStop(voiceSource);}
void Re3BuskerAudioReset(){Re3BuskerAudioStop();if(song&&song->IsOpened())song->Close();song.reset();if(alcGetCurrentContext()){if(sources[0])alDeleteSources(2,sources);if(buffers[0])alDeleteBuffers(NUM_STREAMBUFFERS,buffers);if(voiceSource)alDeleteSources(1,&voiceSource);if(voiceBuffer)alDeleteBuffers(1,&voiceBuffer);}std::fill(std::begin(sources),std::end(sources),0);std::fill(std::begin(buffers),std::end(buffers),0);voiceSource=voiceBuffer=0;searched=failed=false;assets={};const auto* api=Re3BuskerApi();if(api)api->audio_stop(api->user,Re3BuskerPlaybackNow(),1);}
