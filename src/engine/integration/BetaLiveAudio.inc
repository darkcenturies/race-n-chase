// Included by the integrated III OpenAL sample manager. The ordinary audio/
// mount may be in use by an open decoder or the pedestrian comment reader.
#include "ModData.h"
#include <array>
#include <filesystem>
#include <fstream>
#include <string>

static bool OpenStreamedSound(CStream* stream, uint32 nFile);

namespace BetaAudio {
namespace fs = std::filesystem;

struct Track {
    uint8 index;
    std::string file;
    bool radio;
};

// Slot bindings are native stream IDs. Only the active pack selects files.
static const std::vector<Track>& Tracks()
{
    static const std::vector<Track> tracks = [] {
        std::vector<Track> result;
        for (const auto& row : ModData::Rows("missions")) {
            if (row.size()!=4 || row[0]!="stream") continue;
            if (row[3]=="story" && !CollectionFeatures::SessionPolicy("StoryAudio")) continue;
            if (row[3]!="all" && row[3]!="story") continue;
            const auto& file=row[2];
            if (file.size()<5 || file.size()>80 || file.find_first_not_of(
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")!=std::string::npos ||
                file.find('.')!=file.size()-4 || (file.substr(file.size()-4)!=".mp3" &&
                file.substr(file.size()-4)!=".wav")) continue;
            uint8 index;
            if (row[1]=="HEAD") index=STREAMED_SOUND_RADIO_HEAD;
            else if (row[1]=="LIPS") index=STREAMED_SOUND_RADIO_LIPS;
            else if (row[1]=="POLICE") index=STREAMED_SOUND_RADIO_POLICE;
            else if (row[1]=="ASUKA_3_SS") index=STREAMED_SOUND_CUTSCENE_ASUKA_3_SS;
            else if (row[1]=="CATALINA1_TEX") index=STREAMED_SOUND_CUTSCENE_CATALINA1_TEX;
            else continue;
            bool duplicate=false;
            for (const auto& old : result) if (index==old.index) duplicate=true;
            if (!duplicate) result.push_back({index,file,index<=STREAMED_SOUND_RADIO_POLICE});
        }
        return result;
    }();
    return tracks;
}
using Files = std::vector<std::string>;
static Files selected;

static const char* Selected(uint32 index)
{
    for (size_t i = 0; i < selected.size(); ++i)
        if (Tracks()[i].index == index && !selected[i].empty()) return selected[i].c_str();
    return nullptr;
}

// Keep links in the running profile. Subsequent switches can discard their
// staging directory without invalidating the installed stream paths.
static bool Stage(const fs::path& source, const fs::path& target)
{
    std::error_code ec;
    if (!fs::is_regular_file(source, ec)) return false;
    if (fs::exists(target, ec)) {
        if (fs::equivalent(source, target, ec)) return true;
        if (!fs::is_regular_file(target, ec) || !fs::remove(target, ec)) return false;
    }
    fs::create_hard_link(source, target, ec);
    return !ec || fs::copy_file(source, target, fs::copy_options::none, ec);
}

// Preflight with the actual game decoder. No OpenAL sources or playback
// buffers are borrowed from the live radio, mission or cutscene.
static uint32 Duration(const char* path, uint8 index)
{
    ALuint sources[2]{}, buffers[NUM_STREAMBUFFERS]{};
    CStream probe(sources, buffers);
    const bool opened = path ? probe.Open(path, GetStreamedSampleRate(index)) : OpenStreamedSound(&probe, index);
    if (!opened) {
        // Close() ignores a decoder which failed to open.
        delete probe.m_pSoundFile;
        probe.m_pSoundFile = nullptr;
        return 0;
    }
    uint32 duration = probe.GetLengthMS();
    if (!path && (!probe.m_pBuffer || !probe.m_pSoundFile->Decode(probe.m_pBuffer))) duration = 0;
    probe.Close();
    return duration;
}

static bool Streams(const fs::path& source, const fs::path& relative, const fs::path& root, bool enabled)
{
    const auto& tracks=Tracks();
    const size_t count=tracks.size();
    if (!count) return false;
    Files next(count);
    std::vector<uint32> lengths(count);
    const auto playing = MusicManager.m_nNextTrack;
    uint32 seek = 0, stationLength = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto& track = tracks[i];
        const auto path = relative / (std::string(enabled ? "on-" : "off-") + track.file);
        if (!Stage(source / track.file, root / path)) return false;
        // The native WAV and mpg123 readers use paths relative to the game.
        next[i] = path.string();
        lengths[i] = Duration(next[i].c_str(), track.index);
        if (!lengths[i]) return false;
        if (track.radio && playing == track.index && !_bIsMp3Active &&
            MusicManager.m_nMusicMode != MUSICMODE_CUTSCENE && !MusicManager.m_bAnnouncementInProgress &&
            !Gta2kMenuMusicOwnsStream() && SampleManager.IsStreamPlaying()) {
            stationLength = lengths[i];
            const auto position = SampleManager.GetStreamedFilePosition();
            seek = position > 0 ? uint32(position) : 0;
        }
    }

    // Keep an in-progress cutscene synchronized to its animation. Its next
    // preload uses the new dialogue. Resume an audible station immediately.
    selected.swap(next);
    const bool retune = stationLength != 0;
    if (retune) {
        const auto pos = seek % stationLength;
        const bool ok = SampleManager.StartStreamedFile(playing, pos);
        if (!ok) {
            selected.swap(next);
            SampleManager.StartStreamedFile(playing, seek);
        }
        SampleManager.SetStreamedVolumeAndPan(nStreamVolume[0], nStreamPan[0], FALSE);
        if (!ok) return false;
    }
    for (size_t i = 0; i < count; ++i) {
        const auto index = tracks[i].index;
        auto& state = MusicManager.m_aTracks[index];
        state.m_nLength = nStreamLength[index] = lengths[i];
        state.m_nPosition = state.WrapPosition(retune && index == playing ? seek : state.m_nPosition);
        if (retune && index == playing) state.m_nLastPosCheckTimer = CTimer::GetTimeInMillisecondsPauseMode();
    }
    return true;
}
} // namespace BetaAudio

bool BetaLiveAudio(const std::string& id, bool enabled, const char* stagedRoot)
{
    namespace fs = std::filesystem;
    if (id.empty() || !_bSampmanInitialised || !stagedRoot || !*stagedRoot ||
        !CollectionFeatures::SessionPolicy("LiveRadio") ||
        (id != ModData::MenuOwner("sounds") && id != ModData::MenuOwner("audio"))) return false;
    const wchar_t* profile = _wgetenv(L"GTA_COLLECTION_MOD_MENU");
    if (!profile || !*profile) return false;
    const auto source = fs::path(stagedRoot) / "audio";
    const auto relative = fs::path("collection-live") / id;
    const auto destination = fs::path(profile) / relative;
    std::error_code ec;
    fs::create_directories(destination, ec);
    if (ec) return false;
    if (id == ModData::MenuOwner("audio")) return BetaAudio::Streams(source, relative, profile, enabled);
    for (const char* file : {"sfx.sdt", "sfx.raw"})
        if (!BetaAudio::Stage(source / file, destination / (std::string(enabled ? "on-" : "off-") + file)))
            return false;
    return SampleManager.ReloadCollectionSoundBanks(enabled);
}

// Verification probes the normal stream resolver and decodes the first buffer
// without starting playback. SFX are checked against resident PCM and metadata.
bool BetaLiveAudioMatches(const std::string& id, bool enabled)
{
    using namespace BetaAudio;
    if (!_bSampmanInitialised) return false;
    const auto folder = fs::path("collection-live") / id;
    const std::string prefix = enabled ? "on-" : "off-";
    if (id == ModData::MenuOwner("audio")) {
        const auto& tracks=Tracks();
        const size_t count=tracks.size();
        if (!count || selected.size()!=count) return false;
        for (size_t i = 0; i < count; ++i) {
            const auto index = tracks[i].index;
            if (selected[i] != (folder / (prefix + tracks[i].file)).string()) return false;
            const auto length = Duration(nullptr, index);
            if (!length || uint32(SampleManager.GetStreamedFileLength(index)) != length ||
                MusicManager.m_aTracks[index].m_nLength != length) return false;
        }
        return true;
    }
    if (id != ModData::MenuOwner("sounds") || !fpSampleDataHandle ||
        SampleManager.IsSampleBankLoaded(SFX_BANK_0) != LOADING_STATUS_LOADED) return false;
    std::ifstream table(folder / (prefix + "sfx.sdt"), std::ios::binary);
    std::ifstream audio(folder / (prefix + "sfx.raw"), std::ios::binary);
    for (uint32 i = 0; i < NEW_SAMPLEBANK_START; ++i) {
        tSample item{};
        if (!table.read(reinterpret_cast<char*>(&item), sizeof(item)) ||
            SampleManager.GetSampleLength(i) != item.nSize / sizeof(uint16) ||
            SampleManager.GetSampleBaseFrequency(i) != item.nFrequency ||
            SampleManager.GetSampleLoopStartOffset(i) != item.nLoopStart ||
            SampleManager.GetSampleLoopEndOffset(i) != item.nLoopEnd) return false;
    }
    auto* pcm = reinterpret_cast<const char*>(nSampleBankMemoryStartAddress[SFX_BANK_0]);
    int32 left = nSampleBankSize[SFX_BANK_0];
    if (!pcm || left <= 0 || !audio.seekg(nSampleBankDiscStartOffset[SFX_BANK_0])) return false;
    std::array<char, 32768> block;
    while (left > 0) {
        const int32 count = left < int32(block.size()) ? left : int32(block.size());
        if (!audio.read(block.data(), count) || std::memcmp(block.data(), pcm, count)) return false;
        pcm += count;
        left -= count;
    }
    return true;
}
