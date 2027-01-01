#pragma once
#include "Font.h"
#include <array>
#include <fstream>
#include <string>

// This precedes the managed profile handoff. Never resolve a path from the
// unverified game folder. Step numbers are part of the progress callback ABI.
struct StartupPresentation {
    static constexpr int count = 8;
    std::array<std::wstring, count> labels;
    std::string font;
    StartupPresentation() {
        std::ifstream input("engine/profiles/loading.tsv", std::ios::binary | std::ios::ate);
        if (!input || input.tellg() > 2097152) return;
        input.seekg(0);
        std::string line;
        while (std::getline(input, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.compare(0, 13, "startup-font\t") == 0) {
                auto name = line.substr(13);
                if (name.size() > 4 && name.size() <= 64 && name.substr(name.size()-4)==".txd" &&
                    name.substr(0,name.size()-4).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos)
                    font = "engine/resources/models/" + name;
                continue;
            }
            if (line.size() <= 10 || line.size() > 106 || line.compare(0,8,"startup\t") ||
                line[8] < '0' || line[8] >= '0'+count || line[9]!='\t') continue;
            auto& out = labels[line[8]-'0'];
            const char* text = line.data()+10;
            const int size = int(line.size()-10);
            if (!out.empty() || line.find_first_of("\t\r\0",10,3) != std::string::npos) continue;
            wchar_t buffer[96];
            int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, size, buffer, 96);
            if (n > 0) out.assign(buffer, n);
        }
    }
    static const StartupPresentation& get() {
        static const StartupPresentation data;
        return data;
    }
};

// Setup precedes RenderWare and the original folder selection. Use the Latin
// rows of FONT_BANK from the existing package and the game's own advances.
// Only accept the shipped 1024 x 1024 PAL8 font2 layout. No general TXD loader.
class StartupBank {
    std::vector<BYTE> coverage;
    int16 widths[3 * 193]{};

public:
    StartupBank()
    {
        std::ifstream file(StartupPresentation::get().font, std::ios::binary);
        if (!file || !CFont::ModMetrics(widths, false)) return;
        // TXD header, font1, pager, then the native font2 texture.
        file.seekg(28 + 263296 + 66688);
        BYTE header[112]{}, palette[256][4]{};
        DWORD length = 0;
        if (!file.read((char*)header, sizeof(header)) || memcmp(header + 32, "font2", 6) ||
            header[0] != 21 || header[24] != 8 || header[97] != 0x25 ||
            header[104] || header[105] != 4 || header[106] || header[107] != 4 ||
            header[108] != 8 || header[111] != 0 ||
            !file.read((char*)palette, sizeof(palette)) ||
            !file.read((char*)&length, sizeof(length)) || length != 1024 * 1024) return;
        coverage.resize(1024 * 80 * 6);
        if (!file.read((char*)coverage.data(), coverage.size())) { coverage.clear(); return; }
        for (auto& pixel : coverage) pixel = palette[pixel][3];
    }

    bool Draw(HDC dc, const wchar_t* text, int width, int baseline, float scale) const
    {
        if (coverage.empty()) return false;
        int advance = 0;
        for (auto c = text; *c; ++c) {
            if (*c < 32 || *c > 126) return false;
            advance += widths[FONT_BANK * 193 + *c - 32] * 2;
        }
        // PrintChar uses a 16-column atlas with 64 x 80 glyphs. Overlap the
        // transparent cell margins before scaling the line onto the black frame.
        const int stride = advance + 64;
        std::vector<DWORD> line(stride * 80);
        int pen = 0;
        for (auto c = text; *c; ++c) {
            const int glyph = *c - 32;
            const int start = (glyph / 16) * 80 * 1024 + (glyph % 16) * 64;
            // In this font2 layout the next row of symbols starts two
            // scanlines inside the last Latin row. Leave that overlap blank,
            // keeping the full cell height and the earlier rows' descenders.
            const int rows = glyph / 16 == 5 ? 78 : 80;
            for (int y = 0; y < rows; ++y)
                for (int x = 0; x < 64; ++x) {
                    DWORD& pixel = line[y * stride + pen + x];
                    DWORD ink = coverage[start + y * 1024 + x] * 0x010101u;
                    if (ink > pixel) pixel = ink;
                }
            pen += widths[FONT_BANK * 193 + glyph] * 2;
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = stride;
        info.bmiHeader.biHeight = -80;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        const int height = int(18 * scale + 0.5f);
        const int span = int(advance * 0.375f * scale + 0.5f);
        const int old = SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        int copied = StretchDIBits(dc, (width - span) / 2, baseline - height, span, height,
            0, 0, advance, 80, line.data(), &info, DIB_RGB_COLORS, SRCCOPY);
        SetStretchBltMode(dc, old);
        return copied > 0;
    }
};
