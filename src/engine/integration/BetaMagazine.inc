namespace BetaMagazine {
static void apply(const char *name, RpGeometry *g)
{
#if __has_include("BetaTitle.inc")
    if (CGeneral::faststricmp(name, "donkeymag") || !BetaPress::Enabled("beta-donkey-magazine") ||
        !g || g->instData || (g->flags & rw::Geometry::NATIVE) || g->numVertices != 24 ||
        g->numTriangles != 12 || g->matList.numMaterials != 1) return;
    auto *cover = g->matList.materials[0];
    if (!BetaStands::uses(cover, "donkeymag")) return;
    auto *source = cover->texture->raster;
    if (!source || source->width != 128 || source->height != 128) return;
    // The approved artwork was drawn on a 3x nearest-neighbour view. Keep
    // every title pixel, including its shadow, without resampling the back.
    static const unsigned char title[96][111][3] = {
#include "BetaTitle.inc"
    };
    auto *image = source->toImage();
    if (!image) return;
    image->convertTo32();
    auto *out = rw::Image::create(384,384,32);
    if (out) out->allocate();
    if (!out || !out->pixels || !image->pixels || image->depth != 32) {
        if (out) out->destroy();
        image->destroy();
        return;
    }
    for (int y = 0; y < 384; ++y) {
        for (int x = 0; x < 384; ++x) {
            auto *dst = out->pixels + y*out->stride + x*4;
            memcpy(dst, image->pixels + (y/3)*image->stride + (x/3)*4, 4);
            if (x >= 6 && x < 117 && y >= 3 && y < 99)
                memcpy(dst, title[y-3][x-6], 3);
        }
    }
    auto *raster = rw::Raster::createFromImage(out);
    out->destroy();
    image->destroy();
    if (!raster) return;
    auto *texture = RwTextureCreate(raster);
    if (!texture) { RwRasterDestroy(raster); return; }
    RwTextureSetName(texture, "beta_donkey");
    RwTextureSetFilterMode(texture, rwFILTERLINEAR);
    RwTextureSetAddressing(texture, rwTEXTUREADDRESSWRAP);
    RpMaterialSetTexture(cover, texture);
    RwTextureDestroy(texture);
#endif
}
}
