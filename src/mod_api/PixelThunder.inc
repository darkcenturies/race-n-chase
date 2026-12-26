// The OpenAL backend owns the source and follows the game effects bus.
#include <mpg123.h>
#include "ThunderClips.inc"
namespace {
constexpr int thunderRate=24000;
constexpr int thunderCount=thunderRate*7;
struct Recording {
    int16_t samples[thunderCount]{};
    bool ready=false;
    bool decode(const unsigned char* mp3,size_t bytes,int start){
        if(ready)return true;
        mpg123_handle* track=mpg123_new(nullptr,nullptr);
        if(!track)return false;
        int pos=0,used=0;
        if(mpg123_open_feed(track)==MPG123_OK && mpg123_feed(track,mp3,bytes)==MPG123_OK){
            while(used<thunderCount){
                int16_t pcm[4096];
                size_t got=0;
                int status=mpg123_read(track,reinterpret_cast<unsigned char*>(pcm),sizeof(pcm),&got);
                if(status==MPG123_NEW_FORMAT){
                    long rate=0;int channels=0,encoding=0;
                    if(mpg123_getformat(track,&rate,&channels,&encoding)!=MPG123_OK ||
                       rate!=48000 || channels!=2 || encoding!=MPG123_ENC_SIGNED_16)break;
                }else if(status!=MPG123_OK && status!=MPG123_NEED_MORE)break;
                for(size_t i=0;i+3<got/sizeof(int16_t) && used<thunderCount;i+=4,++pos){
                    if(pos<start)continue;
                    float ramp=used<240?used/240.f:used>thunderCount-thunderRate?(thunderCount-used)/float(thunderRate):1.f;
                    samples[used++]=int16_t((pcm[i]+pcm[i+1]+pcm[i+2]+pcm[i+3])*.25f*ramp);
                }
                if(status==MPG123_NEED_MORE)break;
            }
        }
        mpg123_delete(track);
        ready=used==thunderCount;
        return ready;
    }
};
Recording distantThunder,closeThunder;
ALuint stormVoice=0,stormBuffer=0;
float stormGain=0;
void ReleaseThunder(){
    if(stormVoice)alDeleteSources(1,&stormVoice);
    if(stormBuffer)alDeleteBuffers(1,&stormBuffer);
    stormVoice=stormBuffer=0;
}
void ServiceThunder(int effects,int fade){
    if(!stormVoice)return;
    ALint state=0;
    alGetSourcei(stormVoice,AL_SOURCE_STATE,&state);
    if(state==AL_STOPPED){ReleaseThunder();return;}
    alSourcef(stormVoice,AL_GAIN,stormGain*effects*fade/(128.f*128.f));
    if(CTimer::GetIsPaused()){
        if(state==AL_PLAYING)alSourcePause(stormVoice);
    }else if(state==AL_PAUSED || state==AL_INITIAL)alSourcePlay(stormVoice);
}
}
bool Re3PlayThunder(bool sheltered){
    if(!ALContext || alcGetCurrentContext()!=ALContext)return false;
    ReleaseThunder();
    const auto& event=pixel_storm::storm;
    alGetError();
    alGenSources(1,&stormVoice);
    alGenBuffers(1,&stormBuffer);
    if(alGetError()!=AL_NO_ERROR){ReleaseThunder();return false;}
    const bool close=event.nearby>.5f;
    Recording& clip=close?closeThunder:distantThunder;
    if(!(close?clip.decode(thunder534023,sizeof(thunder534023),thunderRate*48/100):
               clip.decode(thunder581125,sizeof(thunder581125),thunderRate*36/10))){
        ReleaseThunder();
        return false;
    }
    alBufferData(stormBuffer,AL_FORMAT_MONO16,clip.samples,sizeof(clip.samples),thunderRate);
    alSourcef(stormVoice,AL_PITCH,.965f+float((event.seed>>8)&255u)*.00027f);
    alSourcei(stormVoice,AL_BUFFER,stormBuffer);
    alSourcei(stormVoice,AL_SOURCE_RELATIVE,AL_TRUE);
    alSourcef(stormVoice,AL_ROLLOFF_FACTOR,0);
    alSource3f(stormVoice,AL_POSITION,.84f*event.pan,0,-1);
    stormGain=(.48f+event.nearby)*(sheltered?.48f:1.f);
    if(alGetError()!=AL_NO_ERROR){ReleaseThunder();return false;}
    return true;
}
