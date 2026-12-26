#pragma once
#include <cmath>
#include "BetaHudGlyphs.h"

namespace BetaHud {
// Round the origin and extent separately so repeated glyphs have the same
// width and height even when the pen advances by a fractional pixel.
template<class Rect>
Rect pixelAligned(Rect r) {
    const float cell = r.right - r.left;
    float width = floorf(cell);
    const float height = floorf(r.bottom - r.top + .5f);
    r.left = floorf(r.left + .5f);
    r.top = floorf(r.top + .5f);
    // EFIGS uses a 19-unit fixed advance. A zero occupies 18 texels in
    // a 32-texel cell with a .001 UV inset on the 512-wide sheet. Leave
    // one screen pixel between strokes without changing the pen advance.
    if (width >= 12.f) {
        const float advance = floorf(cell * 19.f / 32.f);
        const float limit = floorf((advance - 1.f) * (32.f - .001f * 512.f) / 18.f);
        width = fminf(width - 1.f, limit);
    }
    r.right = r.left + width;
    r.bottom = r.top + height;
    return r;
}

// Coordinates use the approved 575 x 290 corner crop. The frame starts at (370,46).
struct Ramp {
    unsigned top, middle, bottom;

    static unsigned mix(unsigned a, unsigned b, float t) {
        unsigned result = 0;
        for (int shift = 0; shift <= 16; shift += 8) {
            const float m = float((a >> shift) & 255), n = float((b >> shift) & 255);
            result |= unsigned(m + (n-m)*t + 0.5f) << shift;
        }
        return result;
    }
    unsigned at(float t) const {
        if (top == bottom) return top;
        return t < .5f ? mix(top, middle, 2*t) : mix(middle, bottom, 2*t-1);
    }
};
constexpr Ramp shadow{0,0,0};
constexpr Ramp money{0xff6940,0xd31510,0xaa163f};
constexpr Ramp life{0xffb16a,0xf26b33,0xdc3957};
constexpr Ramp armour{0xe7ed98,0xb2c797,0x65b9b2};
constexpr Ramp gold{0xfec979,0xfec979,0xfec979};
// The E3 frame and illustration occupy a single gold texture. Preserve
// the dark linework and map the original gold highlights to the clock.
inline unsigned weaponInk(unsigned red, float t) {
    const unsigned value = red < 245 ? red*255/248 : 255;
    const unsigned rgb = gold.at(t);
    unsigned result = 0;
    for (int shift = 0; shift <= 16; shift += 8)
        result |= ((((rgb >> shift) & 255)*value + 127)/255) << shift;
    return result;
}

// The heading bank draws a 40-row cell at half height. Its 32 rows
// of ink therefore need a two-unit drop for the reference 1:8 offset.
inline float headingShadow(float scaleY) { return fmaxf(1.f, floorf(scaleY*2.f + .5f)); }

inline float counterShadow(float height) { return floorf(height/174.f + .5f); }

constexpr Ramp countdown{0xff3434,0xff0000,0xd90000};

constexpr Ramp mission{0x9ce5ff,0x509bff,0x3866e3};

// Keep the heading weight within an 18 x 24 footprint. Reserve four
// texels for the openings so both holes of an 8 survive small HUD scales.
inline bool digitPixel(int digit, int x, int y, bool original) {
    if (digit == 1 || y < 0 || y >= 24) return original;
    if (x >= 18) return false; // The stock 4 spills into the next fixed cell.
    const bool left = x < 7, right = x >= 11;
    const bool upper = y >= 5 && y < 10, lower = y >= 14 && y < 19;
    const bool bar = !upper && !lower;
    const bool corner = (x == 0 || x == 17) && (y == 0 || y == 23);
    switch (digit) {
    case 0: return !corner && (left || right || y < 5 || y >= 19);
    case 2: return !corner && (bar || (upper ? right : left));
    case 3: return !corner && (bar || right) && !(x < 3 && y >= 10 && y < 14);
    case 4: return right || (left && y < 14) || (y >= 11 && y < 16);
    case 5: return !corner && (bar || (upper ? left : right));
    case 6: return !corner && (left || bar || (lower && right));
    case 7: {
        // One continuous diagonal below the cap, two rows per step.
        const int edge = 10 - (y-6)/2;
        return y < 6 || (x >= edge && x < edge+8);
    }
    case 8: return !corner && (left || right || bar) &&
                   !((y == 11 || y == 12) && (x < 2 || x >= 16));
    case 9: return !corner && (right || bar || (upper && left));
    default: return original;
    }
}

struct IconSource {
    // Quantize the two silhouettes at the cash font's 14-row resolution.
    // Keep the wanted badge at screen resolution to preserve its points.
    const unsigned char* pixels;
    int width, height, stride;
    unsigned char alpha(bool symbol, int x, int y, int w, int h) const {
        if (symbol) {
            x = (2*x+1)*17/(2*w);
            y = (2*y+1)*14/(2*h);
            w = 17;
            h = 14;
        }
        int samples = 0;
        for (int j = 0; j < 8; ++j) {
            const int row = ((8*y+j)*2+1)*height/(16*h);
            for (int i = 0; i < 8; ++i) {
                const int column = ((8*x+i)*2+1)*width/(16*w);
                samples += pixels[row*stride+column];
            }
        }
        return samples >= 121*64 ? 255 : 0;
    }
};

inline const Glyph& glyph(int c) {
    if (c >= '0' && c <= '9') return shapes[c-'0'];
    switch (c) {
    case 'L': return levelL;
    case 'E': return levelE;
    case 'V': return levelV;
    case '$': return shapes[10];
    case ':': return shapes[11];
    case '{': return shapes[13];
    case '[': return shapes[14];
    case ']': return shapes[15];
    default: return shapes[12]; // negative cash
    }
}

struct Face {
    float width, height, gap, depth;
    Ramp colour;
    bool italic = false;
    float advance(int c) const {
        if (c == '1') return width * (italic ? .65f : .72f);
        if (c == '4') return width * 1.06f;
        if (c == '$') return width * 1.04f;
        if (c == ':') return width * .46f;
        return width;
    }
};
constexpr Face cashFace{22.2f,31,3,3.5f,money};
constexpr Face lifeFace{22.7f,31,3.2f,3.5f,life};
constexpr Face armourFace{22.7f,31,3.2f,3.5f,armour};
constexpr Face ammoFace{11.8f,12,2.4f,2,gold,true};
constexpr Face timerFace{23,30,3.3f,3.5f,countdown};
constexpr float timerRight = 498, timerTop = 234;

// Keep translated or custom labels on the engine's full font.
template<class Char> bool isLevel(const Char* label) {
    if (!label) return false;
    for (int i = 0; i < 5; ++i)
        if (label[i] != "LEVEL"[i] && label[i] != "level"[i]) return false;
    return label[5] == 0;
}

// Sink receives a horizontal span per connected part of a scanline. No atlas,
// texture bindings or font metrics are changed for menus or mission lettering.
template<class Sink>
struct Panel {
    Sink& sink;
    // Anchor armour independently so health flashes and narrow ones cannot move it.
    static constexpr float heartX = 235.f;
    float shieldX = 121.f;

    void paint(int c, float x, float y, float w, float h, Ramp ramp, bool italic = false) {
        const auto& g = italic && c >= '0' && c <= '9' ? smallDigits[c-'0'] : glyph(c);
        for (int row = 0; row < g.height; ++row) {
            unsigned bits = g.rows[row];
            if (!bits) continue;
            const float t = float(row)/(g.height-1);
            const float left = x + (italic ? (.5f-t)*h*.26f : 0);
            const unsigned colour = ramp.at(t);
            const float y0 = y+h*row/g.height, y1 = y+h*(row+1)/g.height;
            int column = 0;
            while (bits) {
                while (!(bits & 1u)) { ++column; bits >>= 1; }
                const int start = column;
                while (bits & 1u) { ++column; bits >>= 1; }
                sink.span(left+w*(g.width-column)/g.width, y0,
                          left+w*(g.width-start)/g.width, y1, colour);
            }
        }
    }

    template<class Char>
    float text(const Char* value, float right, float y, const Face& face) {
        float width = -face.gap;
        for (auto s=value; *s; ++s) width += face.advance(*s) + face.gap;
        const float left = right - width * (face.italic ? .5f : 1.f);
        for (int pass = face.depth > 0 ? 1 : 0; pass >= 0; --pass) {
            float x = left + pass*face.depth;
            for (auto s=value; *s; ++s) {
                const float w = face.advance(*s);
                const float dy = *s == ':' ? .24f : *s == '$' ? -.08f : 0;
                const float sy = *s == ':' ? .67f : *s == '$' ? 1.16f : 1;
                paint(*s, x, y+pass*face.depth+dy*face.height, w, sy*face.height,
                      pass ? shadow : face.colour, face.italic);
                x += w+face.gap;
            }
        }
        return left;
    }
    template<class Char> void timer(const Char* value) {
        text(value,timerRight,timerTop,timerFace);
    }
    template<class Char> void level(const Char* value, bool label = true) {
        const float y = timerTop + timerFace.height + 10;
        const float left = text(value,timerRight,y,timerFace);
        if (label) text("LEVEL",left-14,y,timerFace);
    }
    void icon(int c, float x, float y, float w, float h, Ramp colour) {
        paint(c,x+3,y+3,w,h,shadow);
        paint(c,x,y,w,h,colour);
    }
    template<class Char> void ammunition(const Char* s, bool demoFrame) {
        // Story has a taller solid gold band. Keep the yellow rows above it.
        text(s,433.5f,demoFrame ? 134.5f : 122.f,ammoFace);
    }
    template<class Char> void health(const Char* s) {
        text(s,353,135,lifeFace);
    }
    template<class Char> void protection(const Char* s) {
        shieldX = text(s,heartX-11,135,armourFace)-37;
    }
    void heart() { icon('{',heartX,134,38,32,life); }
    void shield() { icon('[',shieldX,134,33,32,armour); }
    void star(int index, bool active) {
        const float x = 455.5f-46.1f*index;
        if (active) paint(']',x,179,34,30,gold);
        else paint(']',x+2,181,34,30,shadow);
    }
    template<class Char> void clock(const Char* s, bool timed) {
        text(s,353,47,{24,31,3.5f,timed ? 0.f : 3.5f,timed ? shadow : gold});
    }
};
// Only replace the cash glyphs. The current HUD owns their tint and shadow.
template<class Char, class Sink>
bool cash(const Char* text, unsigned colour, float depth, Sink& sink) {
    auto face = cashFace;
    face.colour = {colour, colour, colour};
    face.depth = depth;
    Panel<Sink>{sink}.text(text,353,91,face);
    return true;
}
} // namespace BetaHud
