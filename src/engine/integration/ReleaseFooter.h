#pragma once
#include <string>

// The release follows the mounted package, including updates that keep re3.exe.
namespace ReleaseFooter {
static CSprite2d logo;
static bool loaded;

// Follow the same parent links as Back, including dynamically added Mod Loader pages.
static bool InOptions(int page, bool beforeGame)
{
    for (int i = 0; i < MENUPAGES && page >= 0 && page < MENUPAGES; ++i) {
        if (page == MENUPAGE_OPTIONS) return true;
        if (page == MENUPAGE_START_MENU || page == MENUPAGE_PAUSE_MENU || page == MENUPAGE_NONE)
            return false;
        page = aScreens[page].m_PreviousPage[beforeGame ? 0 : 1];
    }
    return false;
}

static void Unload()
{
    logo.Delete();
    loaded = false;
}

static void Load()
{
    const char* path = "models/race-n-chase.png";
    FILE* file = fopen(path, "rb");
    // Classic runs from the original-data view. Its engine assets stay in
    // the shared runtime instead of being copied into the game's models.
    std::string shared;
    if (!file) {
        const char* cache = std::getenv("GTA_COLLECTION_CACHE");
        if (!cache || !*cache) return;
        shared = std::string(cache) + "/runtime/re3/" + path;
        path = shared.c_str();
        file = fopen(path, "rb");
    }
    if (!file) return;
    fclose(file);
    auto* image = rw::readPNG(path);
    if (!image) return;
    auto* raster = rw::Raster::createFromImage(image);
    image->destroy();
    if (!raster) return;
    logo.m_pTexture = RwTextureCreate(raster);
    if (!logo.m_pTexture) RwRasterDestroy(raster);
}

static void Draw(uint8 alpha)
{
    const char* release = std::getenv("GTA_COLLECTION_RELEASE");
    if (!release || !*release || !alpha) return;
    const size_t length = std::strlen(release);
    if (length > 20 || std::strspn(release, "0123456789.-RC") != length) return;

    if (!loaded) {
        Load();
        loaded = true;
    }

    // Keep the label centred in the strip between the two built-in badges.
    wchar label[21];
    AsciiToUnicode(release, label);
    const auto previous = CFont::Details;
    CFont::SetBackgroundOff();
    CFont::SetPropOn();
    CFont::SetRightJustifyOff();
    CFont::SetFontStyle(FONT_LOCALE(FONT_HEADING));
    CFont::SetWrapx(SCREEN_WIDTH);
    CFont::SetDropShadowPosition(0);
    const float scaleX = MENU_X(MENUHEADER_WIDTH * .42f);
    const float scaleY = MENU_Y(MENUHEADER_HEIGHT * .42f);
    CFont::SetScale(scaleX, scaleY);
    float width = CFont::GetStringWidth(label, true);
    const float limit = SCREEN_WIDTH * .24f;
    if (width > limit) {
        CFont::SetScale(scaleX * limit / width, scaleY);
        width = limit;
    }
    const float mid = SCREEN_WIDTH * .5f;
    const float height = SCREEN_HEIGHT * .068f;
    const float logoWidth = height * (150.f / 136.f);
    const auto raster = rw::GetRenderStatePtr(rw::TEXTURERASTER);
    const auto filter = rw::GetRenderState(rw::TEXTUREFILTER);
    const auto blend = rw::GetRenderState(rw::VERTEXALPHA);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
    RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
    const CRGBA ink(0, 0, 0, alpha);
    if (logo.m_pTexture)
        logo.Draw(mid - logoWidth * .5f, SCREEN_HEIGHT * .878f, logoWidth, height, ink);
    rw::SetRenderStatePtr(rw::TEXTURERASTER, raster);
    rw::SetRenderState(rw::TEXTUREFILTER, filter);
    rw::SetRenderState(rw::VERTEXALPHA, blend);

    CFont::SetColor(ink);
    BetaHud::CounterInk noAutomaticShadow;
    CFont::PrintString(mid - width * .5f, SCREEN_HEIGHT * .945f, label);
    CFont::Details = previous;
}
}
