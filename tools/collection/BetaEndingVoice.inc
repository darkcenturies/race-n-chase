#include "CollectionFeatures.h"
#include <fstream>
#include <vector>

// The player validates the mounted END.MP3 and the PCM voice files.
// The asset contains just the reconstructed voice. Apply the envelope before
// re3 separates stereo and only inside the edited sample interval.
class BetaEndingVoice {
    static constexpr int rate = 44100;
    static constexpr int splice = 75 * rate + 950 * rate / 1000;
    // Dollars.wav bridges 91 ms before the old voice splice to 72 ms after.
    // Its stereo residual excludes the backing provided by the mounted song.
    static constexpr int lead = 4013, joinFrames = lead + 3175;
    std::vector<int16> voice, backing, join;

    static bool LoadPcm(const char* file, int samples, std::vector<int16>& data)
    {
        if (!file || !*file) return false;
        std::ifstream input(file, std::ios::binary | std::ios::ate);
        const size_t bytes = samples * sizeof(int16);
        if (input.tellg() != 44 + bytes) return false;
        data.resize(samples);
        input.seekg(44);
        if (input.read(reinterpret_cast<char*>(data.data()), bytes)) return true;
        data.clear();
        return false;
    }

    // The same two bars recur 374510 stereo frames earlier. Decode the
    // clean beat independently so seeking and live toggles use the same mix.
    bool LoadBacking(const char* path)
    {
        mpg123_handle* track = mpg123_new(nil, nil);
        if (!track) return false;
        long hz = 0;
        int channels = 0, encoding = 0;
        constexpr int start = splice - lead - 374510;
        backing.resize(2 * (rate + lead));
        const size_t bytes = backing.size() * sizeof(int16);
        size_t got = 0;
        const bool ok = mpg123_open(track, path) == MPG123_OK &&
            mpg123_getformat(track, &hz, &channels, &encoding) == MPG123_OK &&
            hz == rate && channels == 2 && encoding == MPG123_ENC_SIGNED_16 &&
            mpg123_seek(track, start, SEEK_SET) == start &&
            mpg123_read(track, reinterpret_cast<unsigned char*>(backing.data()), bytes, &got) == MPG123_OK &&
            got == bytes;
        mpg123_delete(track);
        return ok;
    }
public:
    explicit BetaEndingVoice(const char* path)
    {
        if (strcasecmp(path, "audio\\end.mp3") && strcasecmp(path, "audio/end.mp3")) return;
        if (!CollectionFeatures::BetaStory() ||
            !LoadPcm(std::getenv("GTA_COLLECTION_CREDITS_VOICE"), 499221, voice)) return;
        if (!LoadBacking(path)) {
            voice.clear();
            return;
        }
        // Older installations can still play their original continuation.
        LoadPcm(std::getenv("GTA_COLLECTION_CREDITS_JOIN"), 2 * joinFrames, join);
        // Shorten the breath after "dollars" by 340 ms with a 20 ms crossfade.
        constexpr int cut = 340 * rate / 1000, blend = rate / 50;
        for (int i = 0; i < blend; ++i) {
            const float weight = float(i) / blend;
            voice[cut+i] = int16((1.f-weight)*voice[cut+i] + weight*voice[2*cut+i]);
        }
        voice.erase(voice.begin()+cut+blend, voice.begin()+2*cut+blend);
    }

    bool Loaded() const { return !voice.empty(); }

    void Mix(int16* pcm, int frames, int64 first) const
    {
        const int64 offset = first - splice;
        const int begin = join.empty() ? 0 : -lead;
        if (offset >= int64(voice.size()) || offset + frames <= begin ||
            !CollectionFeatures::BetaCredits()) return;
        for (int i = offset < begin ? int(begin - offset) : 0; i < frames; ++i) {
            const int j = int(offset) + i;
            if (j >= int(voice.size())) break;
            const int k = j + lead;
            if (!join.empty() && k < joinFrames) {
                for (int c = 0; c < 2; ++c) {
                    const float sample = join[2*k+c] + 0.34f * backing[2*k+c];
                    pcm[2*i+c] = int16(sample < -32768.f ? -32768.f : sample > 32767.f ? 32767.f : sample);
                }
                continue;
            }
            const float t = float(j) / rate;
            const float remaining = float(voice.size() - j) / rate;
            // Match the music under the original dialogue, cross back to
            // the live track after the shot, then let the solo rise under the fade.
            const float live = t < 0.034f ? 1.f - t / 0.034f :
                t < 0.88f ? 0.f : t < 1.f ? (t - 0.88f) / 0.12f : 1.f;
            const float music = remaining < 1.6f ? 1.f - 0.66f * remaining / 1.6f : 0.34f;
            for (int c = 0; c < 2; ++c) {
                auto& sample = pcm[2*i+c];
                const float bed = j < rate ? live * sample * (t < 0.034f ? 1.f : music) +
                    (1.f - live) * backing[2*k+c] * music : sample * music;
                const float mixed = bed + voice[j];
                sample = int16(mixed < -32768.f ? -32768.f : mixed > 32767.f ? 32767.f : mixed);
            }
        }
    }
};
