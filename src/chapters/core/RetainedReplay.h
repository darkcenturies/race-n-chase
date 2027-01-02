#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace rnc { namespace replay {

// A character can have many adjacent materials but only one live pose.
// The source address may stay constant while an animation advances. Compare
// all rows against a CPU snapshot, never against write-combined GPU memory.
// Restart only on fence completion. No references to the caller survive.
template<std::size_t Bytes, unsigned Capacity>
class Palette {
    std::array<unsigned char, Bytes> last{};
    unsigned count{};

public:
    void restart() { count = 0; }

    bool append(void* mapped, const void* rows, unsigned& index) {
        if (!rows || !mapped) return false;
        if (count && !std::memcmp(last.data(), rows, Bytes)) {
            index = count - 1;
            return true;
        }
        if (count >= Capacity) return false;
        index = count++;
        std::memcpy(last.data(), rows, Bytes);
        std::memcpy(static_cast<unsigned char*>(mapped) + index * Bytes, last.data(), Bytes);
        return true;
    }
};

// One cache per fenced frame slot. A command references the slot's current
// indirect arguments, descriptors and pose buffer, never a previous picture's
// transforms. Locate it by argument offset, not by flush number: splitting an
// earlier batch at an alpha draw need not invalidate later commands.
template<class Segment, std::size_t Limit>
class Cache {
    static constexpr unsigned capacity = 256;
    struct Entry {
        Segment segment{};
        unsigned first{};
        bool busy{};
    };
    std::array<std::uint16_t, Limit> indices{};
    std::vector<Entry> entries;
    unsigned cursor{};

    Segment* acquire(unsigned first) {
        if (first >= Limit) return nullptr;
        auto& index = indices[first];
        if (!index) {
            if (entries.size() < capacity) {
                entries.emplace_back();
                index = std::uint16_t(entries.size());
            } else {
                // A primary can still refer to every claimed secondary until
                // the next fence. Saturation is a normal inline fallback.
                unsigned attempts = 0;
                while (entries[cursor].busy) {
                    if (++attempts == capacity) return nullptr;
                    cursor = (cursor + 1) % capacity;
                }
                indices[entries[cursor].first] = 0;
                index = std::uint16_t(cursor + 1);
                cursor = (cursor + 1) % capacity;
            }
        }
        auto& entry = entries[index - 1];
        if (entry.busy) return nullptr;
        entry.busy = true;
        entry.first = first;
        return &entry.segment;
    }

public:
    // Only after waiting for this slot, or tearing down its command pool.
    void restart() { for (auto& entry : entries) entry.busy = false; }
    void clear() { entries.clear(); indices.fill(0); cursor = 0; }

    template<class F>
    void visit(F fn) { for (auto& entry : entries) fn(entry.segment); }

    // Return the number of ordered runs executed. The caller emits the
    // remainder inline, including the whole list on failure. A stable prefix
    // may survive a moving tail. Bound this to two secondaries per flush so a
    // changing scene cannot fragment an otherwise cheap multi-draw.
    template<class Run, class Key, class Equal, class Record, class Execute>
    std::size_t submit(const std::vector<Run>& runs, unsigned minimum, Key key,
                       Equal same, Record record, Execute execute) {
        if (runs.empty()) return 0;
        const auto end = runs.back().first + runs.back().count;
        std::size_t start = 0;
        while (start < runs.size()) {
            const auto first = runs[start].first;
            if (end - first < minimum) break;
            auto* slot = acquire(first);
            if (!slot) break;
            auto& previous = key(*slot);
            std::size_t n = 0;
            while (n < previous.size() && start + n < runs.size() &&
                   same(previous[n], runs[start + n])) ++n;
            const auto draws = n ? runs[start+n-1].first + runs[start+n-1].count - first : 0;
            if (!n || draws < minimum || (start+n < runs.size() && (start || n < 2))) {
                previous.assign(runs.begin() + start, runs.end());
                slot->valid = false;
                break;
            }
            if (n != previous.size()) {
                previous.resize(n);
                slot->valid = false;
            }
            const bool hit = slot->valid;
            if (!hit) slot->valid = record(*slot, start, start + n);
            if (!slot->valid) break;
            execute(*slot, hit, draws);
            start += n;
        }
        return start;
    }
};
}}
