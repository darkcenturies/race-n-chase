// Private paired build only. Decode straight to the original PCM buffer.
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#include "dr_flac.h"

extern "C" __declspec(dllexport) bool BetaDecodeFlac(const void *src, unsigned bytes,
    drflac_int16 *out, unsigned samples, unsigned channels, unsigned rate)
{
    drflac *f = drflac_open_memory(src, bytes, nullptr);
    if (!f) return false;
    bool ok = f->bitsPerSample == 16 && channels == f->channels && rate == f->sampleRate &&
        channels && !(samples % channels) &&
        drflac_read_pcm_frames_s16(f, samples / channels, out) == samples / channels;
    drflac_close(f);
    return ok;
}
