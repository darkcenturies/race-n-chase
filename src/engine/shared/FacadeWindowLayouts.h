#pragma once
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <iterator>
#include "ModData.h"

namespace gta2k_pixel {
// Rectangles were measured on the active campaign texture images. The
// 128-unit coordinates refer to texture UVs, independent of source size.
struct PaneGrid {
    std::uint8_t x, y, stepX, stepY, width, height, columns, rows;
    std::uint8_t omittedRepeatV = 0; // one-based V repeat, zero keeps every repeat
    std::uint8_t stepXTenths = 0;
    constexpr unsigned left(unsigned column) const {
        return x + column * stepX + (column * stepXTenths + 5) / 10;
    }
};
struct FacadeLayout {
    std::string texture;
    float occupancy;
    bool extended;
    std::uint16_t width, height;
    std::uint8_t warmPercent;
    PaneGrid groups[12];
    int replacementModel = -1;
    int casinoModel = -1, casinoLodModel = -1;
    std::uint8_t horizontalRoomPeriod = 0;
};
inline bool ValidFacade(const FacadeLayout& layout) {
    if(!layout.width || !layout.height || layout.warmPercent>=100 || layout.horizontalRoomPeriod>=16)return false;
    unsigned paneCount=0;
    for(const auto& grid:layout.groups){
        if(!grid.columns || !grid.rows)continue;
        if(!grid.width || !grid.height || grid.omittedRepeatV>=16 ||
           grid.stepXTenths>9 || grid.left(grid.columns-1)+grid.width>128 ||
           grid.y+(grid.rows-1)*grid.stepY+grid.height>128 ||
           (grid.columns>1 && grid.stepX<grid.width) ||
           (grid.rows>1 && grid.stepY<grid.height))return false;
        paneCount+=grid.columns*grid.rows;
    }
    if(!paneCount || paneCount>255)return false;
    return true;
}

inline constexpr unsigned PaneTile = 128, PaneTilesAcross = 8;
inline constexpr unsigned PaneAtlasSize = PaneTile * PaneTilesAcross;
inline constexpr unsigned TilesPerPage = PaneTilesAcross * PaneTilesAcross;

inline void ReadFacadeLayouts(std::vector<FacadeLayout>& layouts, const char* table, bool extended)
{
    for (const auto& row : ModData::Rows(table)) {
        if (row.size()<20 || row.size()>130 || row.size()%10 || row[0]!="pane" || row[1].empty()) continue;
        FacadeLayout item{};
        item.texture=row[1];
        item.extended=extended;
        int w,h,warm,period;
        if (!ModData::Integer(row[2],w) || w<1 || w>65535 ||
            !ModData::Integer(row[3],h) || h<1 || h>65535 ||
            !ModData::Integer(row[4],warm) || warm<0 || warm>=100 ||
            !ModData::Integer(row[5],item.replacementModel) ||
            !ModData::Integer(row[6],item.casinoModel) ||
            !ModData::Integer(row[7],item.casinoLodModel) ||
            !ModData::Integer(row[8],period) || period<0 || period>=16 ||
            !ModData::Number(row[9],item.occupancy) || item.occupancy<0 || item.occupancy>=1) continue;
        item.width=std::uint16_t(w);
        item.height=std::uint16_t(h);
        item.warmPercent=std::uint8_t(warm);
        item.horizontalRoomPeriod=std::uint8_t(period);
        bool valid=true;
        for (size_t i=10; valid && i<row.size(); i+=10) {
            std::uint8_t g[10]{};
            for (size_t j=0; j<10; ++j) {
                int value;
                if (!ModData::Integer(row[i+j],value) || value<0 || value>255) { valid=false; break; }
                g[j]=std::uint8_t(value);
            }
            if (!g[6] || !g[7]) valid=false;
            item.groups[i/10-1]={g[0],g[1],g[2],g[3],g[4],g[5],g[6],g[7],g[8],g[9]};
        }
        if (valid && ValidFacade(item)) layouts.push_back(item);
        if (layouts.size()>=255) break;
    }
}

inline const std::vector<FacadeLayout>& FacadeLayouts()
{
    static const auto layouts=[] {
        std::vector<FacadeLayout> result;
        ReadFacadeLayouts(result,"world",false);
        if (result.size()>TilesPerPage) result.resize(TilesPerPage);
        std::stable_sort(result.begin(),result.end(),[](const FacadeLayout& a,const FacadeLayout& b){
            return _stricmp(a.texture.c_str(),b.texture.c_str())<0;
        });
        return result;
    }();
    return layouts;
}

template <typename WriteRow>
void WriteFacadePaneRows(unsigned page, WriteRow writeRow)
{
    const auto& layouts=FacadeLayouts();
    if (page>3) return;
    for (unsigned i=page*TilesPerPage; i<layouts.size() && i<(page+1)*TilesPerPage; ++i) {
        const unsigned left = i % PaneTilesAcross * PaneTile;
        const unsigned top = (i % TilesPerPage) / PaneTilesAcross * PaneTile;
        unsigned pane = 0;
        for (const auto& grid : layouts[i].groups)
            for (unsigned y = 0; y < grid.rows; ++y)
                for (unsigned x = 0; x < grid.columns; ++x) {
                    const unsigned startX = left + grid.left(x);
                    const unsigned startY = top + grid.y + y * grid.stepY;
                    ++pane;
                    for (unsigned v = 0; v < grid.height; ++v)
                        writeRow(startX, startY + v, grid.width, grid.height, v, pane,
                                 (layouts[i].horizontalRoomPeriod << 4) | grid.omittedRepeatV);
                }
    }
}

template <typename WriteRow>
void WriteFacadePaneRows(WriteRow writeRow)
{
    WriteFacadePaneRows(0,[&](unsigned x,unsigned y,unsigned w,unsigned h,unsigned,unsigned pane,unsigned flags){
        writeRow(x,y,w,h,pane,flags);
    });
}

inline unsigned char LookupFacadeTile(const char* texture,unsigned width,unsigned height,bool extended)
{
    const auto begin = FacadeLayouts().begin(), end = FacadeLayouts().end();
    const auto found = std::lower_bound(begin, end, texture,
        [](const FacadeLayout& value, const char* name) { return _stricmp(value.texture.c_str(), name) < 0; });
    if (found==end || _stricmp(found->texture.c_str(),texture) || (found->extended && !extended)) return 0;
    if (width!=found->width || height!=found->height) {
        if (!extended || width!=height || (width!=32 && width!=64 && width!=128)) return 0;
    }
    return static_cast<unsigned char>(found - begin + 1);
}

// The same textures recur in both material passes. Never retain a resource
// pointer across streaming. Raster size and profile also affect tile selection.
inline unsigned char FindFacadeTile(const char* texture, unsigned width, unsigned height, bool extended = false)
{
    if (!texture || !*texture) return 0;
    struct Entry {
        char name[33]{};
        unsigned width{}, height{};
        bool extended{};
        unsigned char tile{};
    };
    static thread_local Entry entries[1021]{};
    auto& hit = entries[(reinterpret_cast<std::uintptr_t>(texture) >> 4) % 1021];
    if (hit.width == width && hit.height == height && hit.extended == extended && !std::strcmp(hit.name, texture))
        return hit.tile;
    const auto tile = LookupFacadeTile(texture, width, height, extended);
    const auto length = std::strlen(texture);
    if (length < sizeof hit.name) {
        std::memcpy(hit.name, texture, length + 1);
        hit.width = width;
        hit.height = height;
        hit.extended = extended;
        hit.tile = tile;
    }
    return tile;
}

inline void ApplyFacadeTile(unsigned char tile, float warmth, float night, unsigned seed, float (&layout)[4], int model = -1)
{
    if (!tile || tile>FacadeLayouts().size()) return;
    const auto& material = FacadeLayouts()[tile - 1];
    const bool casino = material.casinoModel >= 0;
    if (casino && model != material.casinoModel && (model < 0 || model != material.casinoLodModel)) return;
    if (material.replacementModel >= 0 && material.replacementModel != model) return;
    const unsigned index = (tile - 1) % TilesPerPage;
    layout[0] = float(index % PaneTilesAcross) / PaneTilesAcross;
    layout[1] = float(index / PaneTilesAcross) / PaneTilesAcross;
    layout[2] = night;
    const float materialClass = casino ? 1536.f : material.replacementModel >= 0 ? 1280.f : 1024.f;
    const float profile = material.replacementModel >= 0 ? material.occupancy : warmth;
    layout[3] = materialClass + seed + profile;
}

inline void SelectFacadeWindow(const char* texture, unsigned width, unsigned height,
                               float night, unsigned seed, float (&layout)[4])
{
    const auto tile = FindFacadeTile(texture, width, height);
    if (tile) ApplyFacadeTile(tile, FacadeLayouts()[tile - 1].warmPercent * .01f, night, seed, layout);
}
}
