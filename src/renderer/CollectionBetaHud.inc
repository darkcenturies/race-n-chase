#include "BetaHeading.h"
#include "BetaHud.h"
#include "BetaResults.h"
#include "BetaRewardIcons.h"

namespace BetaHud {
struct Batch {
    // Same vertex order as CSprite2d::AddSpriteToBank. Keep the staging area
    // off the game stack and below librw D3D9's 10,000-vertex draw limit.
    static RwIm2DVertex* vertices() {
        static RwIm2DVertex buffer[1536];
        return buffer;
    }
    int count = 0;

    void flush(RwRaster* texture = nullptr, bool translucent = false) {
        if (!count) return;
        void* raster = nullptr;
        uint32 ztest = 0, zwrite = 0, alpha = 0, shade = 0, filter = 0;
        RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &raster);
        RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &ztest);
        RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zwrite);
        RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &alpha);
        if (texture) {
            RwRenderStateGet(rwRENDERSTATESHADEMODE, &shade);
            RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &filter);
            RwRenderStateSet(rwRENDERSTATESHADEMODE, (void*)rwSHADEMODEGOURAUD);
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
        }
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, texture);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, nil);
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, nil);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(uintptr_t)(texture != nullptr || translucent));
        RwIm2DRenderPrimitive(rwPRIMTYPETRILIST, vertices(), count);
        RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)(uintptr_t)ztest);
        RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)(uintptr_t)zwrite);
        RwRenderStateSet(rwRENDERSTATETEXTURERASTER, raster);
        RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(uintptr_t)alpha);
        if (texture) {
            RwRenderStateSet(rwRENDERSTATESHADEMODE, (void*)(uintptr_t)shade);
            RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)(uintptr_t)filter);
        }
        count = 0;
    }
};

// Map the cash study's coordinates to the current HUD layout. Round shared
// scanline boundaries once so adjoining spans cannot leave a hairline gap.
struct CashBatch : Batch {
    const float x0 = SCREEN_SCALE_FROM_RIGHT(WEAPON_X);
    const float y0 = SCREEN_SCALE_Y(27.0f);
    const float sx = SCREEN_SCALE_X(64.0f)/128.46f;
    const float sy = SCREEN_SCALE_Y(62.0f)/124.45f;

    void span(float l, float t, float r, float b, unsigned rgb) {
        const float left = floorf(x0+(l-370)*sx+.5f), right = floorf(x0+(r-370)*sx+.5f);
        const float top = floorf(y0+(t-46)*sy+.5f), bottom = floorf(y0+(b-46)*sy+.5f);
        if (left >= right || top >= bottom) return;
        if (count == 1536) flush();
        const CRGBA ink(rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255);
        CSprite2d::SetVertices(vertices()+count, CRect(left,top,right,bottom), ink,ink,ink,ink,
                               0,0,0,0,0,0,0,0);
        count += 6;
    }
};

static bool drawCash(const wchar* text, const CRGBA& colour, float shadowPixels) {
    CashBatch batch;
    const unsigned rgb = (colour.r << 16) | (colour.g << 8) | colour.b;
    if (!cash(text,rgb,shadowPixels/batch.sy,batch)) return false;
    batch.flush();
    return true;
}

// Retain the source while cached so a HUD dictionary reload cannot
// accidentally reuse the same address for a different weapon.
static RwTexture* weaponSource;
static CSprite2d weaponSprite;
static int weaponArt;
static bool weaponFrame, weaponShade;

static void releaseWeapon() {
    weaponSprite.Delete();
    if (weaponSource) RwTextureDestroy(weaponSource);
    weaponSource = nullptr;
}

static bool drawWeapon(int weapon, bool framed, bool shaded, const CRect& rect, float drop) {
    const auto* view = WeaponBindings::Icon(weapon);
    const int art = view ? weapon : 0;
    if (!art && !(framed && shaded)) return false;
    const int base = view ? view->base : Re3AlphaWeaponIconBase(weapon);
    if (base < 0 || base >= NUM_HUD_SPRITES) return false;
    auto* texture = CHud::Sprites[base].m_pTexture;
    if (!texture || !texture->raster) return false;
    if (texture != weaponSource || art != weaponArt || framed != weaponFrame || shaded != weaponShade) {
        RewardArt projection;
        if (view && !renderReward(projection, weapon, *view)) return false;
        releaseWeapon();
        auto* img = texture->raster->toImage();
        if (!img) return false;
        img->convertTo32();
        RwRaster* raster = nullptr;
        if (img->pixels && img->depth == 32 && img->height > 1) {
            for (int y = 0; y < img->height; ++y) {
                const float t = float(y)/(img->height-1);
                auto* pixel = img->pixels + y*img->stride;
                for (int x = 0; x < img->width; ++x, pixel += 4) {
                    if (art) rewardPixel(pixel, projection, x*64/img->width, y*64/img->height, framed);
                    if (!framed || !shaded) continue;
                    const unsigned ink = weaponInk(pixel[0], t);
                    pixel[0] = ink >> 16;
                    pixel[1] = (ink >> 8) & 255;
                    pixel[2] = ink & 255;
                }
            }
            raster = RwRasterCreate(img->width,img->height,32,rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
            if (raster && !RwRasterSetFromImage(raster,img)) {
                RwRasterDestroy(raster);
                raster = nullptr;
            }
        }
        RwImageDestroy(img);
        if (!raster) return false;
        weaponSprite.m_pTexture = RwTextureCreate(raster);
        if (!weaponSprite.m_pTexture) {
            RwRasterDestroy(raster);
            return false;
        }
        RwTextureSetFilterMode(weaponSprite.m_pTexture,rwFILTERNEAREST);
        texture->addRef();
        weaponSource = texture;
        weaponArt = art;
        weaponFrame = framed;
        weaponShade = shaded;
    }
    if (framed && shaded)
        weaponSprite.Draw(CRect(rect.left+drop, rect.top+drop, rect.right+drop, rect.bottom+drop), CRGBA(0,0,0,255));
    weaponSprite.Draw(rect, CRGBA(255,255,255,255));
    return true;
}

static bool inCounters;
CounterInk::CounterInk() : previous(inCounters) { inCounters = true; }
CounterInk::~CounterInk() { inCounters = previous; }
// Timed counters, health, cash, clock and stars already submit a complete
// shadow pass. Keep those aligned passes and the black clock exception.
bool automaticShadow() {
    return !inCounters && CFont::Details.style == FONT_HEADING &&
           CollectionFeatures::BetaHud() && CFont::ModIsLatin();
}
static bool inMission;

const Ramp* headingRamp(int bank, const CRGBA& colour) {
    if (bank != CFont::Details.bank + FONT_HEADING || !CollectionFeatures::BetaHud() ||
        !CFont::ModIsLatin()) return nullptr;
    const unsigned rgb = (colour.r << 16) | (colour.g << 8) | colour.b;
    return ramp(rgb,inMission,inCounters && CollectionFeatures::BetaFonts());
}

// Colour at submission time. All glyphs stay on the original font bank.
struct MissionInk {
    MissionInk() { inMission = true; }
    ~MissionInk() { inMission = false; }
};

struct ResultBatch : Batch {
    uint8 opacity;
    CRGBA ink(unsigned rgb) const {
        return CRGBA(rgb >> 16, (rgb >> 8) & 255, rgb & 255, opacity);
    }
    void strip(char ch, int pixels, int half, float l, float t, float r, float b,
               unsigned top, unsigned bottom) {
        // At most fourteen glyphs, two strips and three passes (504 vertices).
        const int index = ch - 32;
        const float u = ((index % 16)*32 + (ch == '!' ? 2 : 0)) / 512.f;
        const float v = ((index / 16)*40 + half*16) / 512.f;
        const float u1 = u + pixels / 512.f, v1 = v + 16 / 512.f;
        // Snap the face and its shadow to the same pixel grid.
        CSprite2d::SetVertices(vertices()+count,
            CRect(floorf(l+.5f),floorf(t+.5f),floorf(r+.5f),floorf(b+.5f)),
            ink(bottom),ink(bottom),ink(top),ink(top), u,v,u1,v,u1,v1,u,v1);
        count += 6;
    }
};
} // namespace BetaHud

static RwRaster* BetaResultMask()
{
    if (!CollectionFeatures::BetaHud() || !CFont::ModIsLatin()) return nullptr;
    // Sample the original heading directly, including its soft edges and wear.
    auto* texture = CFont::Sprite[FONT_HEADING].m_pTexture;
    auto* mask = texture ? RwTextureGetRaster(texture) : nullptr;
    return mask && mask->width == 512 && mask->height == 512 ? mask : nullptr;
}

static bool DrawBetaResult(const wchar* text, uint8 alpha, bool alertActive = false)
{
    auto* mask = BetaResultMask();
    if (!mask) return false;
    BetaHud::ResultBatch batch;
    batch.opacity = alpha;
    if (!BetaResults::draw(text, SCREEN_WIDTH, SCREEN_HEIGHT, batch, alertActive)) return false;
    batch.flush(mask);
    return true;
}
