#pragma once
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <iterator>

namespace gta2k_pixel {
// Rectangles were measured on the active campaign texture images. The
// 128-unit coordinates refer to texture UVs, independent of source size.
struct PaneGrid {
    std::uint8_t x, y, stepX, stepY, width, height, columns, rows;
    std::uint8_t omittedRepeatV = 0; // one-based V repeat, zero keeps every repeat
};
struct FacadeLayout {
    const char* texture;
    std::uint16_t width, height;
    std::uint8_t warmPercent;
    PaneGrid groups[8];
    int replacementModel = -1;
    int casinoModel = -1, casinoLodModel = -1;
    std::uint8_t horizontalRoomPeriod = 0;
};
inline constexpr FacadeLayout FacadeLayouts[] = {
    // Authored Staunton glass is qualified by model ID. Entries without an
    // ID are apartments clear of any timed window overlay.
    // The Staunton block wraps U by three repeats partway through a window.
    // The first window row is cropped at the top of its lowest UV repeat.
    {"bluewin256", 128, 128, 76, {{22, 18, 36, 0, 19, 22, 3, 1, 2},
                                {22, 57, 36, 0, 19, 25, 3, 1},
                                {22, 97, 36, 0, 19, 28, 3, 1}}, -1, -1, -1, 3},
    {"comsky128", 128, 128, 52, {{2, 13, 11, 0, 7, 17, 5, 1}, {65, 13, 11, 0, 7, 17, 6, 1}, {2, 50, 11, 0, 7, 16, 5, 1}, {65, 50, 11, 0, 7, 16, 6, 1}, {2, 90, 11, 0, 7, 17, 5, 1}, {65, 90, 11, 0, 7, 17, 6, 1}}, 1442},
    {"comsky64", 64, 64, 52, {{2, 13, 11, 0, 7, 17, 5, 1}, {65, 13, 11, 0, 7, 17, 6, 1}, {2, 50, 11, 0, 7, 16, 5, 1}, {65, 50, 11, 0, 7, 16, 6, 1}, {2, 90, 11, 0, 7, 17, 5, 1}, {65, 90, 11, 0, 7, 17, 6, 1}}, 1543},
    // The tower has ten bays split at the central post. The setback clips the last row.
    {"darkersky256", 128, 128, 82, {{4, 14, 13, 0, 8, 18, 4, 1}, {54, 14, 13, 0, 8, 18, 6, 1}, {4, 48, 13, 0, 8, 10, 4, 1}, {54, 48, 13, 0, 8, 10, 6, 1}, {4, 75, 13, 0, 8, 10, 4, 1}, {54, 75, 13, 0, 8, 10, 6, 1}, {4, 102, 13, 0, 8, 10, 4, 1, 5}, {54, 102, 13, 0, 8, 10, 6, 1, 5}}, 1461},
    {"darkersky64", 64, 64, 82, {{4, 14, 13, 0, 8, 18, 4, 1}, {54, 14, 13, 0, 8, 18, 6, 1}, {4, 48, 13, 0, 8, 10, 4, 1}, {54, 48, 13, 0, 8, 10, 6, 1}, {4, 75, 13, 0, 8, 10, 4, 1}, {54, 75, 13, 0, 8, 10, 6, 1}, {4, 102, 13, 0, 8, 10, 4, 1, 5}, {54, 102, 13, 0, 8, 10, 6, 1, 5}}, 1501},
    {"hilo4_1", 64, 64, 78, {{22, 7, 34, 65, 20, 31, 3, 2}}, 1515},
    {"hilo4_2", 64, 64, 78, {{19, 53, 36, 0, 22, 36, 3, 1}}, 1515},
    {"hilo4_3", 64, 64, 78, {{22, 29, 18, 60, 12, 27, 5, 2}}, 1515},
    {"hilo4_4", 64, 64, 78, {{8, 15, 42, 42, 30, 16, 3, 3}}, 1515},
    {"ind_tenred128", 64, 64, 95, {{26, 25, 57, 64, 18, 22, 2, 2}}},
    {"lodwindowkb1_64", 64, 64, 76, {{11, 20, 59, 0, 40, 86, 2, 1}}, 1536},
    {"lower2_256", 128, 128, 82, {{13, 6, 39, 0, 24, 18, 1, 1}, {52, 6, 39, 0, 24, 18, 2, 1}, {13, 44, 39, 0, 24, 18, 1, 1}, {52, 44, 39, 0, 24, 18, 2, 1}, {13, 84, 39, 0, 24, 28, 1, 1}, {52, 84, 39, 0, 24, 28, 2, 1}}, 1446},
    {"lower_1-256128", 128, 128, 78, {{4, 34, 0, 0, 20, 25, 1, 1}, {31, 34, 36, 0, 30, 25, 2, 1}, {104, 34, 0, 0, 20, 25, 1, 1}}, 1456},
    {"niceten256", 128, 128, 92, {{10, 15, 26, 65, 12, 30, 2, 2}, {77, 15, 25, 65, 14, 30, 2, 2}}},
    {"skybig256128", 128, 128, 64, {{3, 24, 18, 42, 14, 16, 7, 3}}, 1441},
    {"skyblueb128", 128, 128, 45, {{6, 7, 16, 32, 10, 20, 4, 4}, {68, 7, 15, 32, 11, 20, 4, 4}}, 1441},
    {"skyblueblod", 64, 64, 45, {{6, 7, 16, 32, 10, 20, 4, 4}, {68, 7, 15, 32, 11, 20, 4, 4}}, 1544},
    {"skyscrp26b_1", 64, 64, 82, {{13, 6, 39, 0, 24, 18, 1, 1}, {52, 6, 39, 0, 24, 18, 2, 1}, {13, 44, 39, 0, 24, 18, 1, 1}, {52, 44, 39, 0, 24, 18, 2, 1}, {13, 84, 39, 0, 24, 28, 1, 1}, {52, 84, 39, 0, 24, 28, 2, 1}}, 1545},
    {"snipe_1", 64, 64, 78, {{4, 34, 0, 0, 20, 25, 1, 1}, {31, 34, 36, 0, 30, 25, 2, 1}, {104, 34, 0, 0, 20, 25, 1, 1}}, 1534},
    {"snipe_3", 64, 64, 78, {{15, 6, 0, 20, 15, 11, 1, 6}, {45, 6, 19, 20, 16, 11, 2, 6}, {99, 6, 0, 20, 15, 11, 1, 6}}, 1534},
    {"snipe_4", 64, 64, 78, {{14, 6, 73, 16, 22, 9, 2, 7}}, 1534},
    {"uper_floors_1128", 128, 128, 78, {{24, 5, 35, 71, 15, 30, 3, 2}}, 1447},
    // Existing glass on Kenji's pyramid and podium.
    {"window59_64hv", 64, 64, 0, {{4, 4, 64, 0, 56, 85, 2, 1}, {4, 98, 64, 0, 56, 27, 2, 1}}, -1, 1568, 1540},
    {"window62b_64hv", 64, 64, 0, {{3, 5, 0, 37, 122, 32, 1, 2}}, -1, 1568},
    {"windowkb1_64", 64, 64, 76, {{11, 20, 59, 0, 40, 86, 2, 1}}, 1440},
};

constexpr bool FacadePanesFitAtlasTiles() {
    for(const auto& layout:FacadeLayouts){
        if(!layout.width || !layout.height || layout.warmPercent>=100 || layout.horizontalRoomPeriod>=16)return false;
        unsigned paneCount=0;
        for(const auto& grid:layout.groups){
            if(!grid.columns || !grid.rows)continue;
            if(!grid.width || !grid.height || grid.omittedRepeatV>=16 ||
               grid.x+(grid.columns-1)*grid.stepX+grid.width>128 ||
               grid.y+(grid.rows-1)*grid.stepY+grid.height>128 ||
               (grid.columns>1 && grid.stepX<grid.width) ||
               (grid.rows>1 && grid.stepY<grid.height))return false;
            paneCount+=grid.columns*grid.rows;
        }
        if(!paneCount || paneCount>255)return false;
    }
    return true;
}
static_assert(FacadePanesFitAtlasTiles(),"Window pane rectangles must fit their atlas tiles.");
}

namespace gta2k_pixel {
inline constexpr unsigned PaneTile = 128, PaneTilesAcross = 8;
inline constexpr unsigned PaneAtlasSize = PaneTile * PaneTilesAcross;

template <typename WriteRow>
void WriteFacadePaneRows(WriteRow writeRow)
{
    static_assert(std::size(FacadeLayouts) <= PaneTilesAcross * PaneTilesAcross);
    for (unsigned i = 0; i < std::size(FacadeLayouts); ++i) {
        const unsigned left = i % PaneTilesAcross * PaneTile;
        const unsigned top = i / PaneTilesAcross * PaneTile;
        unsigned pane = 0;
        for (const auto& grid : FacadeLayouts[i].groups)
            for (unsigned y = 0; y < grid.rows; ++y)
                for (unsigned x = 0; x < grid.columns; ++x) {
                    const unsigned startX = left + grid.x + x * grid.stepX;
                    const unsigned startY = top + grid.y + y * grid.stepY;
                    ++pane;
                    for (unsigned v = 0; v < grid.height; ++v)
                        writeRow(startX, startY + v, grid.width, grid.height, pane,
                                 (FacadeLayouts[i].horizontalRoomPeriod << 4) | grid.omittedRepeatV);
                }
    }
}

inline unsigned char FindFacadeTile(const char* texture, unsigned width, unsigned height)
{
    const auto* begin = std::begin(FacadeLayouts);
    const auto* end = std::end(FacadeLayouts);
    const auto* found = std::lower_bound(begin, end, texture,
        [](const FacadeLayout& value, const char* name) { return _stricmp(value.texture, name) < 0; });
    if (found == end || _stricmp(found->texture, texture) ||
        width != found->width || height != found->height) return 0;
    return static_cast<unsigned char>(found - begin + 1);
}

inline constexpr float OfficeOccupancy(int model)
{
    // Dense curtain-wall texture repeats expose far more window slots than
    // the masonry layouts. Tune each detail level to a similar lit count.
    switch (model) {
    case 1441: // csky_skyscrp23
    case 1544: // lody_skyscrp23
        return .07f;
    case 1446: // lower2_256 and its matching LOD
    case 1545:
        return .09f;
    case 1461: // skyscrapenew and lodscrapenew share the same forty panes
    case 1501:
        return .05f;
    default:
        return .22f;
    }
}

inline void ApplyFacadeTile(unsigned char tile, float warmth, float night, unsigned seed, float (&layout)[4], int model = -1)
{
    if (!tile) return;
    const auto& material = FacadeLayouts[tile - 1];
    const bool casino = material.casinoModel >= 0;
    if (casino && model != material.casinoModel && (model < 0 || model != material.casinoLodModel)) return;
    if (material.replacementModel >= 0 && material.replacementModel != model) return;
    const unsigned index = tile - 1;
    layout[0] = float(index % PaneTilesAcross) / PaneTilesAcross;
    layout[1] = float(index / PaneTilesAcross) / PaneTilesAcross;
    layout[2] = night;
    const float materialClass = casino ? 1536.f : material.replacementModel >= 0 ? 1280.f : 1024.f;
    const float profile = material.replacementModel >= 0 ? OfficeOccupancy(model) : warmth;
    layout[3] = materialClass + seed + profile;
}

inline void SelectFacadeWindow(const char* texture, unsigned width, unsigned height,
                               float night, unsigned seed, float (&layout)[4])
{
    const auto tile = FindFacadeTile(texture, width, height);
    if (tile) ApplyFacadeTile(tile, FacadeLayouts[tile - 1].warmPercent * .01f, night, seed, layout);
}
}
