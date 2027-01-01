#pragma once
#include <xaudio2.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <vector>
#include <string>
#pragma comment(lib, "xaudio2.lib")

namespace rnc::unified::startup {
// SDT describes one channel per record, in bytes. Keep the paired PCM
// buffers alive until their source voices have been destroyed.
class MenuAudio {
    struct Clip {
        std::vector<short> pcm;
        DWORD rate{};
        IXAudio2SourceVoice* voice{};
    };
    std::map<std::wstring,Clip> clips;
    IXAudio2* engine{};
    IXAudio2MasteringVoice* master{};
    float volume{};
public:
    ~MenuAudio() {
        for(auto& [key,clip]:clips) if(clip.voice) clip.voice->DestroyVoice();
        if(master) master->DestroyVoice();
        if(engine) engine->Release();
    }
    void load(const std::filesystem::path& directory, float gain,
              const std::map<std::wstring,unsigned>& events) {
        if(!(gain>0 && gain<=1) || events.size()>16) return;
        std::ifstream index(directory/"sfx.sdt",std::ios::binary);
        std::ifstream raw(directory/"sfx.raw",std::ios::binary);
        if(!index || !raw) return;
        volume=gain;
        struct Record { DWORD offset,bytes,hz,loopStart,loopEnd; };
        for(auto& [name,id]:events) {
            Record pair[2]{};
            index.clear();
            index.seekg(std::streamoff(id)*sizeof(Record));
            if(!index.read(reinterpret_cast<char*>(pair),sizeof pair)) continue;
            DWORD length=pair[0].bytes,rate=pair[0].hz;
            if(!length || length%2 || length>512000 || rate<8000 || rate>96000 ||
               rate!=pair[1].hz || length!=pair[1].bytes || length>2*rate) continue;
            std::vector<short> samples(length);
            raw.clear();
            for(unsigned channel=0;channel<2;++channel) {
                std::vector<short> mono(length/2);
                raw.seekg(pair[channel].offset);
                if(!raw.read(reinterpret_cast<char*>(mono.data()),length)) break;
                for(size_t i=0;i<mono.size();++i) samples[2*i+channel]=mono[i];
            }
            if(raw) clips.emplace(name,Clip{std::move(samples),rate});
        }
    }
    void play(const std::wstring& name) {
        auto it=clips.find(name);
        if(it==clips.end()) return;
        if(!engine) {
            if(FAILED(XAudio2Create(&engine))) return;
            if(FAILED(engine->CreateMasteringVoice(&master))) return;
            // Do not emit audio from a non-interactive desktop.
            BOOL active=FALSE;
            GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_IO,&active,sizeof active,nullptr);
            master->SetVolume(active?volume:0.f);
        }
        if(!master) return;
        auto& clip=it->second;
        if(!clip.voice) {
            WAVEFORMATEX fmt{WAVE_FORMAT_PCM,2,clip.rate,4*clip.rate,4,16,0};
            if(FAILED(engine->CreateSourceVoice(&clip.voice,&fmt))) return;
        }
        auto* voice=clip.voice;
        voice->Stop();
        voice->FlushSourceBuffers();
        XAUDIO2_BUFFER buf{};
        buf.Flags=XAUDIO2_END_OF_STREAM;
        buf.AudioBytes=UINT32(clip.pcm.size()*sizeof(short));
        buf.pAudioData=reinterpret_cast<const BYTE*>(clip.pcm.data());
        if(SUCCEEDED(voice->SubmitSourceBuffer(&buf))) voice->Start();
    }
    void finish(const std::wstring& name) {
        play(name);
        const auto it=clips.find(name);
        if(it==clips.end() || !it->second.voice) return;
        const auto deadline=GetTickCount64()+300;
        while(GetTickCount64()<deadline) {
            XAUDIO2_VOICE_STATE state{};
            it->second.voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if(!state.BuffersQueued) break;
            Sleep(5);
        }
    }
};
}
