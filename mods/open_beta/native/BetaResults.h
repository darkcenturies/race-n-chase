#pragma once

namespace BetaResults {
// Reference 305 has flat red lettering with a yellow offset, including
// the exclamation mark. Mission outcomes reuse that layout by design.
constexpr unsigned face = 0xf00000, shadow = 0xffc124;
constexpr unsigned objective = 0x50e450, highlight = 0xffffff;
constexpr float resultTop = 360.f;

// Anchor the bottom of the whole wrapped message above the result.
inline float captionBottom(float height) { return (resultTop - 8.f) * height / 448.f; }

// M_PASS uses "$1000", "1000$" or "1000 $" depending on language.
// Trim only a formatted currency suffix on the temporary display string.
template<class Char>
void hideReward(Char* text) {
    Char* end = text;
    while (*end) ++end;
    Char* p = end;
    bool currency = false, amount = false;
    while (p > text) {
        const Char c = p[-1];
        if (c == '$') currency = true;
        else if (c >= '0' && c <= '9') amount = true;
        else if (c != ' ') break;
        --p;
    }
    if (currency && amount && p > text) *p = 0;
}

template<class Char>
bool matches(const Char* text, const char* label) {
    for (; *label; ++text, ++label)
        if (*text != *label && (*label == ' ' || *text != *label + ('a'-'A'))) return false;
    return *text == 0 || (*text == '!' && !text[1]);
}

template<class Char>
bool mission(const Char* text) {
    return matches(text, "MISSION PASSED") || matches(text, "MISSION FAILED");
}

struct Glyph {
    int pixels;  // ink width in the 32 x 40 heading cell
    int width;   // width at a display height of 448
    int gap;     // space before this character
};

inline Glyph glyph(char ch) {
    switch (ch) {
    case 'B': return {18,33,2};
    case 'E': return {18,35,1};
    case '!': return {8,17,2};
    case 'W': return {31,62,2};
    case 'T': return {20,38,2};
    case 'U': return {18,36,5};
    case 'M': return {28,56,2};
    case 'I': return {8,16,2};
    case 'F': return {15,30,2};
    case 'L': return {13,26,2};
    default:  return {18,36,2};
    }
}

// In the 640 x 448 plate the red ink covers approximately x370..614, y360..390.
// The offset ends at x618, y394. Preserve the letter aspect on wide screens.
template<class Char, class Sink>
bool draw(const Char* text, float width, float height, Sink& sink, bool alertActive = false) {
    const bool passed = matches(text,"MISSION PASSED");
    const bool failed = matches(text,"MISSION FAILED");
    const bool wasted = matches(text,"WASTED");
    if (!passed && !failed && !wasted && !matches(text,"BUSTED")) return false;
    // An arrest or death can also fail a mission. Only draw the alert
    // while it occupies the corner. Both native timers continue to run.
    if (alertActive && (passed || failed)) return true;
    const char* letters = passed ? "MISSION PASSED!" : failed ? "MISSION FAILED!" :
                          wasted ? "WASTED!" : "BUSTED!";
    const int count = (passed || failed) ? 15 : (text[6] ? 7 : 6);
    const unsigned colour = passed ? objective : face;
    const unsigned shade = passed ? 0 : shadow;
    const float unit = height / 448.f;
    const float right = width - 21.f*unit;
    const float drop = 4*unit;
    const float halfHeight = 15.5f*unit;
    // The retail lettering stores wear in its alpha channel. Put the shadow
    // colour directly under the face too, so worn strokes reveal gold or
    // black even when the offset shadow misses them.
    for (int pass = 2; pass >= 0; --pass) {
        const float offset = pass == 2 ? drop : 0;
        float x = right - drop + offset;
        const float y = resultTop*unit + offset;
        for (int i = count-1; i >= 0; --i) {
            const char ch = letters[i];
            if (ch == ' ') { x -= 23*unit; continue; }
            const Glyph g = glyph(ch);
            const float size = g.width * unit;
            x -= size;
            for (int half = 0; half < 2; ++half) {
                const float y0 = y + half*halfHeight;
                sink.strip(ch,g.pixels,half,x,y0,x+size,y0+halfHeight,
                           pass ? shade : colour, pass ? shade : colour);
            }
            x -= g.gap*unit;
        }
    }
    return true;
}
}
