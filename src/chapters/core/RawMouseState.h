#pragma once
#include <atomic>
#include <bit>
#include <cstdint>
#include <mutex>

namespace rnc::raw {
// Do not register against an existing mouse, wildcard desktop page or
// unknown device list. Do not remove a replacement registration on exit.
enum class Owner { Free, Self, Other, Unknown };
template<class Entry, class Handle>
Owner owner(const Entry* entries, unsigned count, Handle receiver) {
    if (!entries) return Owner::Unknown;
    Owner result=Owner::Free;
    for (unsigned i=0;i<count;++i) {
        const auto& d=entries[i];
        if (d.usUsagePage!=1) continue;
        if (!d.usUsage) return Owner::Other;
        if (d.usUsage!=2) continue;
        if (!receiver || d.hwndTarget!=receiver || d.dwFlags || result!=Owner::Free)
            return Owner::Other;
        result=Owner::Self;
    }
    return result;
}

struct Delta { std::int32_t x,y; };
static_assert(sizeof(Delta)==sizeof(std::uint64_t));

class Motion {
    std::mutex sample;
    std::uint32_t cutoff{};
    std::atomic<std::uint64_t> packed{};
public:
    // Serialize the cutoff check and publication with the native read. A
    // compare/exchange on the axes alone misses a read that clears zero to
    // zero. The render preview can still observe both axes without waiting.
    void packet(std::uint32_t stamp, bool foreground, bool relative, Delta d) {
        if (!foreground || !relative || !(d.x || d.y)) return;
        const std::lock_guard lock(sample);
        // Compare millisecond stamps modulo 2^32 across GetTickCount wrap.
        if (stamp-cutoff >= 0x80000000u) return;
        const auto v=preview();
        const auto x=std::int64_t(v.x)+d.x, y=std::int64_t(v.y)+d.y;
        if (x<INT32_MIN || x>INT32_MAX || y<INT32_MIN || y>INT32_MAX) return;
        const Delta next{std::int32_t(x),std::int32_t(y)};
        packed.store(std::bit_cast<std::uint64_t>(next));
    }
    Delta read(std::uint32_t stamp) {
        const std::lock_guard lock(sample);
        cutoff=stamp;
        return std::bit_cast<Delta>(packed.exchange(0));
    }
    Delta preview() const { return std::bit_cast<Delta>(packed.load()); }
};

struct Scale {
    float x=1, y=1;
    // Calibrate against the previous pad sample. Reject cursor warps and
    // reverse signs; a raw packet is never added to an SDL delta.
    static void update(float& scale, int pad, int raw) {
        if (pad && raw && (pad>0)==(raw>0)) {
            const float ratio=float(pad)/float(raw);
            if (ratio>=0.25f && ratio<=4.0f) scale=ratio;
        }
    }
    void step(Delta pad, Delta raw) {
        update(x,pad.x,raw.x);
        update(y,pad.y,raw.y);
    }
    void choose(Delta raw, float& sx, float& sy) const {
        if (!raw.x && !raw.y) return;
        // Prefer the existing pad path on contradictory cursor motion.
        if (sx*float(raw.x)<0 || sy*float(raw.y)<0) return;
        if (raw.x) sx=float(raw.x)*x;
        if (raw.y) sy=float(raw.y)*y;
    }
};
}
