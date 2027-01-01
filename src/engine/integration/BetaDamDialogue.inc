// Prefer a complete Story performance. Otherwise edit the mounted takes
// in memory. Neither route takes over the mission or music stream.
#include "GameDataPath.h"
#include <AL/al.h>
#include <AL/alc.h>
#include <mpg123.h>
#include <cstring>
#include <fstream>
#include "ModData.h"
#include <string>
#include <vector>

namespace BetaDamDialogue {
enum Line { Business, Listen, Blood, Learned, Leave, LineCount };
struct Edit { int first, last, gap; }; // milliseconds
static constexpr int rate = 44100;
static int Frames(int ms) { return (ms*441+5)/10; }

struct ScriptLine {
    int maxMs, beat;
    float start, pan;
    std::string local, mounted;
};

// The order belongs to RNCVOX1. Reject partial scripts before taking over.
static const std::vector<ScriptLine>& Script()
{
    static const auto lines=[]() -> std::vector<ScriptLine> {
        std::vector<ScriptLine> result;
        for (const auto& row : ModData::Rows("missions")) {
            if (row.empty() || row[0]!="voice") continue;
            ScriptLine line{};
            int index;
            if (row.size()!=8 || !ModData::Integer(row[1],index) || index!=int(result.size()) ||
                index>=LineCount || !ModData::Integer(row[2],line.maxMs) ||
                line.maxMs<=0 || line.maxMs>30000 || !ModData::Integer(row[3],line.beat) ||
                line.beat<0 || line.beat>3 || !ModData::Number(row[4],line.start) ||
                line.start<0 || line.start>120 || !ModData::Number(row[5],line.pan) ||
                line.pan< -1 || line.pan>1 || row[6].empty() || row[7].empty() ||
                row[6].size()>120 || row[7].size()>120) return {};
            line.local=row[6];
            line.mounted=row[7];
            // Font byte 174 represents n-tilde.
            for (auto* text : {&line.local,&line.mounted}) {
                size_t at;
                while ((at=text->find("\\xAE"))!=std::string::npos) text->replace(at,4,1,char(174));
            }
            result.push_back(line);
        }
        if (result.size()!=LineCount) result.clear();
        return result;
    }();
    return lines;
}

// Win64 little-endian. The header has an eight-byte signature, rate,
// line count and one sample count per line, followed by mono PCM16.
static bool LoadLocal(std::vector<int16> (&lines)[LineCount])
{
    if (Script().empty()) return false;
    const char* folder = Re3UserFilesFolder();
    if (!folder || !*folder) return false;
    std::ifstream file(std::string(folder)+"\\dam-dialogue.dat", std::ios::binary);
    char magic[8];
    uint32 hz, count, lengths[LineCount];
    if (!file.read(magic,sizeof(magic)) || memcmp(magic,"RNCVOX1",sizeof(magic)) ||
        !file.read(reinterpret_cast<char*>(&hz),sizeof(hz)) || hz!=rate ||
        !file.read(reinterpret_cast<char*>(&count),sizeof(count)) || count!=LineCount ||
        !file.read(reinterpret_cast<char*>(lengths),sizeof(lengths))) return false;
    for (int i=0; i<LineCount; ++i)
        if (!lengths[i] || lengths[i]>uint32(Frames(Script()[i].maxMs))) return false;

    // A partial pack must never mix one script's captions with the other's takes.
    std::vector<int16> takes[LineCount];
    for (int i=0; i<LineCount; ++i) {
        takes[i].resize(lengths[i]);
        if (!file.read(reinterpret_cast<char*>(takes[i].data()),lengths[i]*sizeof(int16)))
            return false;
    }
    if (file.peek()!=std::char_traits<char>::eof() || file.bad()) return false;
    for (int i=0; i<LineCount; ++i) lines[i].swap(takes[i]);
    return true;
}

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
    void Cut(std::vector<int16>& line, const std::vector<Edit>& edits, float gain)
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
    bool localTakes=false;
    const char* caption=nullptr;
    uint32 until=0;
    std::vector<int16> lines[LineCount];

    void Prepare()
    {
        if (!alcGetCurrentContext()) return;
        localTakes=LoadLocal(lines);
        if (localTakes) return;
        if (Script().empty()) return;
        Track track;
        std::string loaded;
        int loadedBytes=0, loadedMs=0;
        for (const auto& row : ModData::Rows("missions")) {
            if (row.size()<9 || row.size()>54 || row.size()%3 || row[0]!="take") continue;
            const auto& file=row[1];
            int bytes, ms, id;
            float gain;
            if (file.size()<5 || file.size()>64 || file.find('.')!=file.size()-4 ||
                file.substr(file.size()-4)!=".mp3" ||
                file.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.")!=std::string::npos ||
                !ModData::Integer(row[2],bytes) || bytes<=0 || !ModData::Integer(row[3],ms) ||
                ms<=0 || ms>120000 || !ModData::Integer(row[4],id) || id<0 || id>=LineCount ||
                !lines[id].empty() || !ModData::Number(row[5],gain) || gain<=0 || gain>4) continue;
            std::vector<Edit> edits;
            int duration=0;
            for (size_t i=6; i<row.size(); i+=3) {
                Edit edit{};
                if (!ModData::Integer(row[i],edit.first) || !ModData::Integer(row[i+1],edit.last) ||
                    !ModData::Integer(row[i+2],edit.gap) || edit.first<0 || edit.last<=edit.first ||
                    edit.last>ms || edit.gap<0 || edit.gap>1000) break;
                duration+=edit.last-edit.first+edit.gap;
                edits.push_back(edit);
            }
            if (edits.size()!=(row.size()-6)/3 || duration>30000) continue;
            if (loaded!=file || loadedBytes!=bytes || loadedMs!=ms) {
                loaded.clear();
                track.stereo.resize(2*Frames(ms));
                if (!track.Load(("audio\\"+file).c_str(),bytes)) continue;
                loaded=file;
                loadedBytes=bytes;
                loadedMs=ms;
            }
            track.Cut(lines[id],edits,gain);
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
    void Cue(int id, float t, bool skipping)
    {
        const auto& cue=Script()[id];
        const float start=cue.start, pan=cue.pan;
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
        caption=localTakes ? cue.local.c_str() : cue.mounted.c_str();
        until=CTimer::GetTimeInMilliseconds()+uint32(pcm.size()*1000/rate)+150;
    }
};
} // namespace BetaDamDialogue
