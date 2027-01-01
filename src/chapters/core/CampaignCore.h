#pragma once
// Checked views of the native SCM and save records. No CRT ownership or
// implementation types cross between the PC interpreters.
#include <stdint.h>
#include <string.h>

namespace rnc_campaign {
typedef uint8_t Byte;

inline unsigned u16(const Byte* p) { return p[0] | (unsigned(p[1]) << 8); }
inline unsigned u32(const Byte* p) { return u16(p) | (u16(p+2) << 16); }

struct Script {
    const Byte* data;
    unsigned size;
    unsigned next(unsigned at, unsigned operand, unsigned tag) const {
        if (at > size || size-at < 8 || u16(data+at) != 2 ||
            data[at+2] != operand || data[at+7] != tag) return 0;
        const unsigned end = u32(data+at+3);
        return end >= at+8 && end <= size ? end : 0;
    }
    // Missions::parse validates the overlay directory. The native object
    // loaders run before reading it and use their own fixed-size arrays.
    bool objects(unsigned tag, unsigned capacity, bool savedList) const {
        const unsigned operand = savedList ? 6 : 1;
        const unsigned globals = next(0, operand, tag);
        const unsigned end = next(globals, operand, 0);
        if (!globals || !end || end-globals < 12) return false;
        unsigned pos = globals + 8;
        if (savedList) {
            const unsigned saved = u32(data+pos);
            pos += 4;
            if (saved > (end-pos)/2) return false;
            for (unsigned i=0; i<saved; ++i, pos+=2) {
                unsigned off = u16(data+pos);
                if (off < 8 || off%4 || off > globals-4) return false;
            }
        }
        if (end-pos < 4) return false;
        const unsigned count = u32(data+pos);
        pos += 4;
        if (count > capacity || (end-pos)%24 || count != (end-pos)/24) return false;
        for (unsigned i=1; i<count; ++i)
            if (!memchr(data+pos+i*24, 0, 24)) return false;
        return true;
    }
};

struct SaveLayout {
    unsigned state, additional, stride, maxThreads, ipOffset, stackDepth;
    bool valid(Script slot, Script main, unsigned largest) const {
        if (!slot.data || slot.size < 20 || !main.data || main.size < 8 ||
            memcmp(slot.data, "SCR", 4) || u32(slot.data+4) != slot.size-8) return false;
        const unsigned globals = u32(slot.data+8);
        if (globals != u32(main.data+3) || globals < 8 || globals > main.size-7 ||
            globals > slot.size-20 || memcmp(slot.data+12, main.data, 8)) return false;
        const unsigned left = slot.size-20-globals;
        if (state < 12 || state > left || additional > left-state ||
            u32(slot.data+12+globals) != state) return false;
        const Byte* countAt = slot.data+16+globals+state+additional;
        const unsigned count = u32(countAt);
        const unsigned bytes = left-state-additional;
        const unsigned directory = u32(main.data+globals+3);
        if (directory > main.size || main.size-directory < 20 ||
            u32(countAt-12) != main.size || u32(countAt-8) != largest ||
            u16(countAt-4) != u16(main.data+directory+16) ||
            count > maxThreads || !stride || bytes%stride || count != bytes/stride) return false;
        const unsigned stackAt = ipOffset+4+4*stackDepth;
        if (stackAt+2 > stride) return false;
        for (unsigned i=0; i<count; ++i) {
            const Byte* thread = countAt+4+i*stride;
            // Mission overlays are not persisted in these PC saves.
            if (u32(thread+ipOffset) >= main.size || u16(thread+stackAt) > stackDepth)
                return false;
        }
        return true;
    }
};

struct Extent {
    unsigned image, start, sectors;
    Byte prefix[8];
    bool fits(unsigned firstSector, unsigned total, const Extent* rows, unsigned count) const {
        if (!sectors || start < firstSector || start > total || sectors > total-start) return false;
        for (unsigned i=0; i<count; ++i)
            if (image == rows[i].image && start < rows[i].start + rows[i].sectors &&
                rows[i].start < start + sectors) return false;
        return true;
    }
};

struct Stream {
    unsigned index, bytes;
};

// The in-memory directory is sorted by registration, not by script ID.
// Never install half a binding table if one lookup or version check fails.
template<unsigned Capacity, class Lookup>
bool streams(Script main, const Extent (&files)[Capacity], unsigned registered,
             Lookup find, Stream (&out)[Capacity], unsigned& maximum) {
    unsigned at = main.next(0, 1, 's');
    if (!at || !(at = main.next(at, 1, 0)) || !(at = main.next(at, 1, 1))) return false;
    const unsigned end = main.next(at, 1, 2);
    const unsigned version = main.next(end, 1, 3);
    if (!end || end-at < 16 || !version || main.next(version, 1, 4) != version+16 ||
        !registered || registered > Capacity || u32(main.data+at+12) != registered ||
        end-at-16 != registered*28) return false;
    maximum = u32(main.data+at+8);
    bool matched[Capacity] = {};
    bool marker = false;
    for (unsigned i=0; i<registered; ++i) {
        const Byte* row = main.data+at+16+28*i;
        if (!row[0] || !memchr(row, 0, 20)) return false;
        const int index = find(reinterpret_cast<const char*>(row));
        if (index < 0 || unsigned(index) >= registered || matched[index]) return false;
        matched[index] = true;
        const unsigned bytes = u32(row+24);
        if (bytes < 2 || bytes > maximum || bytes > uint64_t(files[index].sectors)*2048) return false;
        if (!u32(row+20)) {
            if (marker || bytes != 8 || memcmp(files[index].prefix, main.data+version+8, 8)) return false;
            marker = true;
        }
        out[index].index = i;
        out[index].bytes = bytes;
    }
    return marker;
}

template<class Read>
bool payload(Byte* dst, unsigned bytes, Read read, const Byte* prefix=0) {
    if (!dst || bytes < 2 || read(dst, bytes) != bytes) return false;
    if (prefix && memcmp(prefix, dst, bytes < 8 ? bytes : 8)) return false;
    for (unsigned i=0; i<bytes; ++i) if (dst[i]) return true;
    return false;
}
}
