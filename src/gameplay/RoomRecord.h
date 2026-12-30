#pragma once

#include "GameDataPath.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

// Optional local playback for the classic PC release. The stream player's
// CWavFile is private to stream.cpp and owns a separate playback cursor.
namespace RoomRecord {
namespace Detail {
inline unsigned Word(const unsigned char* p) { return p[0] | (p[1] << 8); }
inline unsigned Dword(const unsigned char* p) { return Word(p) | (Word(p + 2) << 16); }

struct Channel {
    int value, index;

    void Decode(unsigned code) {
        static constexpr int steps[] = {
            7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,
            80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,
            494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,
            2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,
            8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,
            27086,29794,32767
        };
        static constexpr int change[] = {-1,-1,-1,-1,2,4,6,8};
        const unsigned magnitude = code & 7;
        const int step = steps[index];
        int delta = step >> 3;
        if (magnitude & 1) delta += step >> 2;
        if (magnitude & 2) delta += step >> 1;
        if (magnitude & 4) delta += step;
        value += (code & 8) ? -delta : delta;
        value = value < -32768 ? -32768 : value > 32767 ? 32767 : value;
        index += change[magnitude];
        index = index < 0 ? 0 : index > 88 ? 88 : index;
    }
};
} // namespace Detail

// Both positions and lengths are stereo frames at 32 kHz. Return one mono
// 16 kHz sample per complete pair. Leave the caller's fallback intact on error.
inline bool Read(const char* path, unsigned expectedBytes, unsigned startFrame,
                 unsigned frames, std::vector<short>& mono) {
    using namespace Detail;
    constexpr unsigned header = 40, bytes = 1024, perBlock = 1017;
    if (!path || !*path || expectedBytes < header + bytes || expectedBytes > 0x7fffffffu ||
        frames < 2 || frames > 600u * 32000u) return false;
    std::unique_ptr<FILE, decltype(&std::fclose)> file(Re3Fopen(path, "rb"), &std::fclose);
    FILE* fp = file.get();
    unsigned char h[header];
    if (!fp || std::fseek(fp, 0, SEEK_END) || std::ftell(fp) != long(expectedBytes) ||
        std::fseek(fp, 0, SEEK_SET) || std::fread(h, 1, header, fp) != header) return false;

    // Restrict the reader to the installed stereo IMA format.
    if (std::memcmp(h, "RIFF", 4) || Dword(h + 4) != expectedBytes - 8 ||
        std::memcmp(h + 8, "WAVEfmt ", 8) || Dword(h + 16) != 20 ||
        Word(h + 20) != 0x11 || Word(h + 22) != 2 || Dword(h + 24) != 32000 ||
        Word(h + 32) != bytes || Word(h + 34) != 4 || Word(h + 36) != 2 ||
        Word(h + 38) != perBlock) return false;

    // Head and Lips carry LIST before the audio. Double Clef places fact
    // after it and can report more frames than the final block supplies.
    unsigned first = 0, capacity = 0, declared = 0, chunks = 0;
    for (unsigned pos = header; pos < expectedBytes;) {
        unsigned char chunk[8];
        if (++chunks > 256 || expectedBytes - pos < 8 ||
            std::fseek(fp, long(pos), SEEK_SET) || std::fread(chunk, 1, 8, fp) != 8) return false;
        pos += 8;
        const unsigned n = Dword(chunk + 4);
        if (n > expectedBytes - pos || (n & 1u) > expectedBytes - pos - n) return false;
        if (!std::memcmp(chunk, "data", 4)) {
            if (first || !n || n % bytes) return false;
            first = pos;
            capacity = n / bytes * perBlock;
        } else if (!std::memcmp(chunk, "fact", 4)) {
            unsigned char count[4];
            if (declared || n < 4 || std::fread(count, 1, 4, fp) != 4) return false;
            declared = Dword(count);
            if (!declared) return false;
        }
        pos += n + (n & 1u);
    }
    const unsigned total = declared && declared < capacity ? declared : capacity;
    if (!first || startFrame > total || frames > total - startFrame ||
        std::fseek(fp, long(first + startFrame / perBlock * bytes), SEEK_SET)) return false;
    std::vector<short> pcm;
    pcm.reserve(frames / 2);
    unsigned skip = startFrame % perBlock;
    int previous = 0;
    bool second = false;
    while (pcm.size() < frames / 2) {
        unsigned char block[bytes];
        if (std::fread(block, 1, bytes, fp) != bytes) return false;
        Channel channels[2];
        for (int c = 0; c < 2; ++c) {
            const auto* p = block + 4 * c;
            if (Word(p + 2) > 88) return false;
            channels[c] = {int(Word(p) ^ 0x8000u) - 32768, p[2]};
        }
        // The predictors supply the first frame. Each group thereafter
        // contains eight low-nibble-first codes per channel, left then right.
        for (unsigned i = 0; i < perBlock && pcm.size() < frames / 2; ++i) {
            if (i) {
                const unsigned k = i - 1;
                const unsigned char* p = block + 8 + (k / 8) * 8 + (k % 8) / 2;
                channels[0].Decode(p[0] >> ((k & 1) * 4));
                channels[1].Decode(p[4] >> ((k & 1) * 4));
            }
            if (i < skip) continue;
            const int sum = channels[0].value + channels[1].value;
            if (second) pcm.push_back(short((previous + sum) / 4));
            else previous = sum;
            second = !second;
        }
        skip = 0;
    }
    // Four milliseconds at either edge keep repeated playback click-free.
    for (unsigned i = 0; i < 64 && i < pcm.size() / 2; ++i) {
        const auto j = pcm.size() - 1 - i;
        pcm[i] = short(pcm[i] * int(i) / 64);
        pcm[j] = short(pcm[j] * int(i) / 64);
    }
    mono.swap(pcm);
    return true;
}
} // namespace RoomRecord
