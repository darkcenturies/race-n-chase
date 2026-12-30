#include "LocalPager.h"

namespace LocalPager {
static Sheet sheet;
static CSprite2d sprite;
static bool tried;

static void release()
{
    sprite.Delete();
    tried = false;
}

static void upload()
{
    Bytes pixels;
    if (!sheet.load(directory(), pixels)) return;
    auto* image = RwImageCreate(Side, Side, 32);
    if (!image) return;
    RwImageSetStride(image, Side * 4);
    RwImageSetPixels(image, pixels.data());
    RwInt32 w, h, depth, format;
    if (RwImageFindRasterFormat(image, rwRASTERTYPETEXTURE, &w, &h, &depth, &format)) {
        auto* raster = RwRasterCreate(w, h, depth, format);
        if (raster) {
            if (RwRasterSetFromImage(raster, image)) sprite.m_pTexture = RwTextureCreate(raster);
            if (!sprite.m_pTexture) RwRasterDestroy(raster);
        }
    }
    RwImageDestroy(image);
}

static bool draw(const wchar* text, float x, float y, float width)
{
    if (!CollectionFeatures::BetaPager() || CollectionFeatures::Enabled("GTA_COLLECTION_CLASSIC") ||
        !(CollectionFeatures::IiiBeta() || CollectionFeatures::BetaStory()) || !supported(text))
        return false;
    if (!tried) {
        tried = true;
        upload();
    }
    if (!sprite.m_pTexture) return false;

    const auto filter = rw::GetRenderState(rw::TEXTUREFILTER);
    const auto alpha = rw::GetRenderState(rw::VERTEXALPHA);
    const auto raster = rw::GetRenderStatePtr(rw::TEXTURERASTER);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
    const float scale = width / Case.w;
    const auto part = [&](Tile tile, int left, int top) {
        const float u = tile.x / float(Side), v = tile.y / float(Side);
        const float r = (tile.x+tile.w) / float(Side), b = (tile.y+tile.h) / float(Side);
        sprite.Draw(CRect(x + scale*left, y + scale*top, x + scale*(left+tile.w), y + scale*(top+tile.h)),
                    CRGBA(255,255,255,255), u,v, r,v, u,b, r,b);
    };
    part(Case, 0, 0);
    if (*text && (CTimer::GetTimeInMilliseconds() / 208) % 2 == 0) part(Lamp, 22, 38);
    for (int cell = 0; text[cell]; ++cell) {
        if (text[cell] == ' ') continue;
        const auto tile = sheet.letter(text[cell]);
        part(tile, 24 + cell*14 + (14-tile.w)/2, 12);
    }
    rw::SetRenderStatePtr(rw::TEXTURERASTER, raster);
    rw::SetRenderState(rw::VERTEXALPHA, alpha);
    rw::SetRenderState(rw::TEXTUREFILTER, filter);
    return true;
}
}
