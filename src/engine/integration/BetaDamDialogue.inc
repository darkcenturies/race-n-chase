// Edit the mounted performances in memory. The PS2 dialogue restoration
// and stock PC mansion take have different timings. Never cut into an
// unknown replacement, and never take over the mission or music stream.
#include "GameDataPath.h"
#include <AL/al.h>
#include <AL/alc.h>
#include <mpg123.h>
#include <initializer_list>

namespace BetaDamDialogue {
enum Line { Business, Listen, Blood, Learned, Leave, LineCount };
struct Edit { int first, last, gap; }; // milliseconds
static constexpr int rate = 44100;
static int Frames(int ms) { return (ms*441+5)/10; }

struct Track {
    std::vector<int16> stereo;
    bool Load(const char* path, int size)
    {
        const char* local = Re3GameDataPath(path,true);
        FILE* file = local ? fopen(local,"rb") : nullptr;
        if (!file) return false;
        const bool match = fseek(file,0,SEEK_END)==0 && ftell(file)==size;
        fclose(file);
        if (!match) return false;
        auto* mp3 = mpg123_new(nullptr,nullptr);
        if (!mp3) return false;
        long hz=0;
        int channels=0, format=0;
        size_t bytes=0;
        const bool ok = mpg123_open(mp3,local)==MPG123_OK &&
            mpg123_getformat(mp3,&hz,&channels,&format)==MPG123_OK &&
            hz==rate && channels==2 && format==MPG123_ENC_SIGNED_16 &&
            mpg123_read(mp3,reinterpret_cast<unsigned char*>(stereo.data()),
                        stereo.size()*sizeof(int16),&bytes)==MPG123_OK &&
            bytes==stereo.size()*sizeof(int16);
        mpg123_delete(mp3);
        return ok;
    }
    void Cut(std::vector<int16>& line, std::initializer_list<Edit> edits, float gain)
    {
        for (auto e : edits) {
            const int begin = Frames(e.first), end = Frames(e.last);
            if (begin<0 || begin>=end || end>int(stereo.size()/2)) {
                line.clear();
                return;
            }
            // Short edge fades remove discontinuities without softening
            // the initial consonant. Fold to mono for camera-relative pan.
            for (int i=begin; i<end; ++i) {
                const float edge=Min(1.f,Min(i-begin,end-1-i)/441.f);
                const float sample=.5f*(stereo[2*i]+stereo[2*i+1])*gain*edge;
                line.push_back(int16(Max(-32767.f,Min(sample,32767.f))));
            }
            line.resize(line.size()+Frames(e.gap));
        }
    }
};

struct Dialogue {
    ALuint source=0, buffer=0;
    ALCcontext* context=nullptr;
    unsigned spoken=0;
    bool paused=false;
    const char* caption=nullptr;
    uint32 until=0;
    std::vector<int16> lines[LineCount];

    void Prepare()
    {
        if (!alcGetCurrentContext()) return;
        Track track;
        track.stereo.resize(2*Frames(56000));
        if (track.Load("audio\\c1_tex.mp3",2556908)) {
            track.Cut(lines[Business],{{38805,39267,36},{41005,42230,20},{43548,43980,0}},.61f);
            track.Cut(lines[Learned],{{52720,54110,0}},.61f);
        } else if (track.Load("audio\\c1_tex.mp3",1043772)) {
            track.Cut(lines[Business],{{40052,40520,36},{42318,43585,20},{44920,45355,0}},.96f);
            track.Cut(lines[Learned],{{54200,55560,0}},.96f);
        }
        track.stereo.resize(2*Frames(20000));
        if (track.Load("audio\\s5_lrqb.mp3",641695)) {
            track.Cut(lines[Listen],{{640,1182,120},{16278,17620,0}},1.26f);
            track.Cut(lines[Blood],{{17620,19040,0}},1.10f);
            track.Cut(lines[Leave],{{13120,13422,65},{14990,15965,0}},1.36f);
        }
    }
    void Stop()
    {
        if (context && context==alcGetCurrentContext()) {
            if (source) {
                alSourceStop(source);
                alDeleteSources(1,&source);
            }
            if (buffer) alDeleteBuffers(1,&buffer);
        }
        source=buffer=0;
        context=nullptr;
        caption=nullptr;
        paused=false;
    }
    void Sync(bool pause, bool skipping)
    {
        if (!source) return;
        if (skipping || context!=alcGetCurrentContext()) { Stop(); return; }
        alSourcef(source,AL_GAIN,float(CMenuManager::m_PrefsSfxVolume)/127.f);
        if (pause==paused) return;
        ALint state=0;
        alGetSourcei(source,AL_SOURCE_STATE,&state);
        if (pause && state==AL_PLAYING) alSourcePause(source);
        if (!pause && state==AL_PAUSED) alSourcePlay(source);
        paused=pause;
    }
    void Cue(Line id, float t, float start, const char* text, float pan, bool skipping)
    {
        if (t<start || (spoken & (1u<<id))) return;
        spoken |= 1u<<id;
        Stop();
        if (skipping || lines[id].empty() || t-start>.25f) return;
        context=alcGetCurrentContext();
        if (!context) return;
        alGenSources(1,&source);
        alGenBuffers(1,&buffer);
        if (!source || !buffer) { Stop(); return; }
        auto& pcm=lines[id];
        alBufferData(buffer,AL_FORMAT_MONO16,pcm.data(),ALsizei(pcm.size()*sizeof(int16)),rate);
        alSourcei(source,AL_SOURCE_RELATIVE,AL_TRUE);
        alSource3f(source,AL_POSITION,pan,0.f,-1.f);
        alSourcef(source,AL_ROLLOFF_FACTOR,0.f);
        alSourcei(source,AL_BUFFER,buffer);
        Sync(false,false);
        alSourcePlay(source);
        caption=text;
        until=CTimer::GetTimeInMilliseconds()+uint32(pcm.size()*1000/rate)+150;
    }
};
} // namespace BetaDamDialogue
