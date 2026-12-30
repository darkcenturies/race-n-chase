#pragma once

// Optional PC pager assets. Keep the two source files and decoded pixels local.
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

namespace LocalPager {
using Bytes = std::vector<std::uint8_t>;
constexpr int Side = 256;
struct Tile { int x, y, w, h; };
constexpr Tile Case{0, 0, 160, 60}, Lamp{164, 0, 28, 22};

inline bool supported(const std::uint16_t* text)
{
    if (!text) return false;
    for (unsigned i = 0; text[i]; ++i)
        if (i == 8 || text[i] < 32 || text[i] > 126) return false;
    return true;
}

inline std::filesystem::path directory()
{
    const auto* path = _wgetenv(L"GTA1_DATA");
    return path ? path : L"C:/Games/GTA Ready2Play/Game/gtadata";
}

inline bool read(const std::filesystem::path& path, Bytes& bytes)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() != std::streamoff(bytes.size())) return false;
    input.seekg(0);
    return bool(input.read(reinterpret_cast<char*>(bytes.data()), bytes.size()));
}

struct Sheet {
    Tile letters[94]{};

    Tile letter(int code) const
    {
        if (code >= 'a' && code <= 'z') code -= 'a' - 'A';
        return letters[code - '!'];
    }

    bool load(const std::filesystem::path& root, Bytes& rgba)
    {
        if (root.empty() || !root.is_absolute()) return false;
        Bytes style(3803547), font(20748);
        return read(root / "style001.g24", style) && read(root / "pager2.fon", font) &&
               decode(style, font, rgba);
    }

    bool decode(const Bytes& style, const Bytes& font, Bytes& rgba)
    {
        // This layout is specific to the high-resolution Liberty City G24.
        // Validate its two sprite records and common palette before sampling.
        if (style.size() != 3803547 || font.size() != 20748 || font[0] != 118 || font[1] != 20)
            return false;
        const auto word = [&](int p) { return style[p] | (style[p+1] << 8); };
        const auto section = [&](int i) { return word(4*i) + 65536u * word(4*i+2); };
        if (section(0) != 336 || section(5) != 991232 || section(9) != 8192 ||
            section(10) != 4458 || section(13) != 14706 || section(14) != 1137400) return false;
        constexpr int colors = 1589353, lookup = 2637929, records = 2651399, pages = 2666105;
        const int palette = word(lookup + 2224*2); // pager font
        if (palette >= 968) return false;
        rgba.assign(Side * Side * 4, 0);
        const auto blit = [&](Tile to, const std::uint8_t* src, int stride) {
            for (int row = 0; row < to.h; ++row) {
                for (int col = 0; col < to.w; ++col) {
                    const auto index = src[row * stride + col];
                    if (!index) continue;
                    // G24 stores 64 interleaved BGRx palettes per 64 KiB page.
                    const int at = colors + 65536*(palette/64) + 4*(palette%64) + 256*index;
                    const int dst = 4*((to.y+row)*Side + to.x+col);
                    rgba[dst] = style[at+2];
                    rgba[dst+1] = style[at+1];
                    rgba[dst+2] = style[at];
                    rgba[dst+3] = 255;
                }
            }
        };
        const auto sprite = [&](int id, Tile to) {
            const int pos = records + 12*id;
            const int column = style[pos+8], row = style[pos+9], page = word(pos+10);
            const int slot = 1544 + word(pos+6);
            if (style[pos] != to.w || style[pos+1] != to.h || word(pos+2) ||
                word(pos+4) != to.w*to.h || slot >= 2229 || word(lookup + 2*slot) != palette ||
                column+to.w > 256 || row+to.h > 256 || page > 17) return false;
            const int offset = 65536*page + 256*row + column;
            if (offset + 256*(to.h-1) + to.w > 1137400) return false;
            blit(to, &style[pages + offset], 256);
            return true;
        };
        if (!sprite(28, Case) || !sprite(29, Lamp)) return false;

        // The FON stream ends with a 768-byte palette. Leave a transparent
        // gutter around the printable characters in our single GPU texture.
        const int end = int(font.size()) - 768;
        int pos = 2;
        for (int i = 0; i < font[0]; ++i) {
            if (pos >= end) return false;
            const int width = font[pos++];
            if (pos + width*20 > end) return false;
            if (i < 94) {
                if (width < 1 || width > 16) return false;
                letters[i] = {1 + 18*(i%14), 64 + 22*(i/14), width, 20};
                blit(letters[i], &font[pos], width);
            }
            pos += width*20;
        }
        return pos == end;
    }
};
}
