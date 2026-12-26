// The OpenAL backend owns the source and follows the game effects bus.
namespace {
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
    static int16_t samples[pixel_storm::count];
    pixel_storm::synthesise(samples,event.seed,event.nearby);
    alBufferData(stormBuffer,AL_FORMAT_MONO16,samples,sizeof(samples),pixel_storm::rate);
    alSourcei(stormVoice,AL_BUFFER,stormBuffer);
    alSourcei(stormVoice,AL_SOURCE_RELATIVE,AL_TRUE);
    alSourcef(stormVoice,AL_ROLLOFF_FACTOR,0);
    alSource3f(stormVoice,AL_POSITION,.84f*event.pan,0,-1);
    stormGain=(.32f+event.nearby)*(sheltered?.48f:1.f);
    if(alGetError()!=AL_NO_ERROR){ReleaseThunder();return false;}
    return true;
}
