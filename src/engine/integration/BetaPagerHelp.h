#pragma once

#include <cstdint>
#include <string>

// The game stores borrowed GXT pointers in its pager queue and brief history.
// Help is replaceable and can be cleared at any time. Own it separately and
// borrow only the eight-character display when the real queue is empty.
namespace BetaPagerHelp {
using Text = std::basic_string<uint16_t>;

inline Text ascii(const std::string& str) { return Text(str.begin(), str.end()); }

template<class Lookup>
Text format(const Text& input, Lookup binding)
{
    Text result;
    bool space = false;
    auto append = [&](uint16_t ch) {
        if (ch <= ' ') { space = !result.empty(); return; }
        if (space) result += ' ';
        space = false;
        // A fragment of a font command cannot be rendered in a scrolling window.
        result += ch == '~' ? '?' : ch;
    };
    for (size_t i = 0; i < input.size();) {
        if (input[i] != '~') { append(input[i++]); continue; }
        const auto end = input.find('~', i + 1);
        if (end == Text::npos) { append(input[i++]); continue; }
        const auto token = input.substr(i + 1, end - i - 1);
        i = end + 1;
        if (token == ascii("n")) append(' ');
        if (token != ascii("k") || i == input.size() || input[i] != '~') continue;
        const auto close = input.find('~', i + 1);
        if (close == Text::npos) continue;
        auto key = binding(input.substr(i + 1, close - i - 1));
        if (key.empty()) key = ascii("Unbound");
        for (auto ch : key) append(ch);
        i = close + 1;
    }
    return result;
}

struct Message {
    Text text;
    size_t pos = 0;
    uint32_t last = 0;
    bool started = false, quick = false;

    void clear() { text.clear(); started = false; pos = 0; }

    void set(const Text& next, bool brief)
    {
        if (next == text) return;
        clear();
        text = next;
        quick = brief;
    }

    void interrupt() { started = false; pos = 0; }

    bool display(uint32_t now, uint16_t (&out)[9])
    {
        if (text.empty()) return false;
        // Hold the first window through the slide-in, including a short key.
        if (!started) { started = true; last = now; }
        const uint32_t interval = pos == 0 ? 1150 : quick ? 110 : 140;
        if (now - last >= interval) {
            last = now;
            if (++pos >= text.size()) { clear(); return false; }
        }
        out[text.copy(out, 8, pos)] = 0;
        return true;
    }
};
}
